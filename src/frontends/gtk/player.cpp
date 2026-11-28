#include "player.h"

#include "lyrics.h"
#include "menus.h"
#include "pages/settings.h"
#include "widgets.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <set>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

std::string volumeText(JsonObject *out)
{
    if (!out)
        return {};
    if (!jbool(out, "hasVolume"))
        return "Fixed";
    const double v = jnum(out, "volume");
    if (jstr(out, "volumeType") == "db") {
        char buf[32];
        g_snprintf(buf, sizeof buf, "%g dB", std::round(v * 10) / 10);
        return buf;
    }
    return std::to_string(int(std::lround(v)));
}

const char *volumeIcon(JsonObject *out)
{
    if (!out || !jbool(out, "hasVolume"))
        return "audio-volume-high-symbolic";
    if (jbool(out, "muted"))
        return "audio-volume-muted-symbolic";
    const double mn = jnum(out, "min"), mx = jnum(out, "max", 100), v = jnum(out, "volume");
    const double f = (v - mn) / std::max(1.0, mx - mn);
    return f < 0.34 ? "audio-volume-low-symbolic" : f < 0.67 ? "audio-volume-medium-symbolic" : "audio-volume-high-symbolic";
}

std::string loopNext(const std::string &cur)
{
    if (cur.empty() || cur == "disabled")
        return "loop";
    if (cur == "loop")
        return "loop_one";
    return "disabled";
}

bool sameKeys(JsonArray *a, JsonArray *b)
{
    auto keys = [](JsonArray *x) {
        std::vector<std::string> k;
        for (guint i = 0; i < jlen(x); ++i)
            k.push_back(jstr(jat(x, i), "key"));
        std::sort(k.begin(), k.end());
        return k;
    };
    const auto ka = keys(a);
    return !ka.empty() && ka == keys(b);
}

// Now Playing's credit lines with Roon's "Show composer credits".
std::vector<std::pair<std::string, JsonArray *>> creditGroups()
{
    JsonObject *info = S().propObj("nowPlayingInfo");
    std::vector<std::pair<std::string, JsonArray *>> out;
    auto add = [&](const char *label, JsonArray *people) {
        if (jlen(people))
            out.emplace_back(label, people);
    };
    add("Performed by", jarr(info, "performedBy"));
    const std::string level = S().propStr("composerCredits");
    if (level == "more" || level == "always") {
        add("Composed by", jarr(info, "composedBy"));
        add("Arranged by", jarr(info, "arrangedBy"));
        if (!sameKeys(jarr(info, "lyricsBy"), jarr(info, "composedBy")))
            add("Lyrics by", jarr(info, "lyricsBy"));
    }
    return out;
}

std::string titleMarkup(const std::string &title, const std::string &albumKey)
{
    if (albumKey.empty())
        return esc(title);
    return "<a href=\"" + esc(href("album", albumKey)) + "\">" + esc(title) + "</a>";
}

GtkWidget *transportButton(const char *icon, const char *tooltip, std::function<void()> fn)
{
    GtkWidget *b = iconButton(icon, tooltip, {"circular", "flat"});
    onClick(b, std::move(fn));
    return b;
}

// --- seek ------------------------------------------------------------------------------------
struct Seek {
    GtkWidget *scale = nullptr, *elapsed = nullptr, *remain = nullptr;
    guint debounce = 0;
    double pending = -1;
    bool updating = false;
};

GtkWidget *seekBar()
{
    auto *s = new Seek;
    GtkWidget *box = vbox(0);
    g_object_set_data_full(G_OBJECT(box), "seek", s, +[](gpointer p) {
        auto *s = static_cast<Seek *>(p);
        if (s->debounce)
            g_source_remove(s->debounce);
        delete s;
    });
    s->scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 1, 1);
    gtk_scale_set_draw_value(GTK_SCALE(s->scale), FALSE);
    gtk_widget_add_css_class(s->scale, "np-seek");
    gtk_widget_set_hexpand(s->scale, TRUE);
    gtk_box_append(GTK_BOX(box), s->scale);
    GtkWidget *times = hbox(0);
    s->elapsed = label("", {"caption", "numeric", "dim-label"});
    s->remain = label("", {"caption", "numeric", "dim-label"}, 1.0f);
    gtk_widget_set_hexpand(s->remain, TRUE);
    setMargins(times, 0, 10, 0, 10);
    gtk_box_append(GTK_BOX(times), s->elapsed);
    gtk_box_append(GTK_BOX(times), s->remain);
    gtk_box_append(GTK_BOX(box), times);
    // The user moves the knob: show where it is, send one seek once it rests.
    g_signal_connect(s->scale, "change-value", cb(+[](GtkRange *, GtkScrollType, double v, gpointer ud) -> gboolean {
        auto *s = static_cast<Seek *>(ud);
        const double len = jnum(S().nowPlaying(), "length");
        s->pending = std::clamp(v, 0.0, std::max(0.0, len));
        gtk_label_set_text(GTK_LABEL(s->elapsed), fmtTime(s->pending).c_str());
        if (s->debounce)
            g_source_remove(s->debounce);
        s->debounce = g_timeout_add(350, +[](gpointer ud) -> gboolean {
            auto *s = static_cast<Seek *>(ud);
            s->debounce = 0;
            if (s->pending >= 0) {
                S().call("seek", J{{"seconds", s->pending}});
                S().seekLocal(s->pending);
            }
            s->pending = -1;
            return G_SOURCE_REMOVE;
        }, s);
        return FALSE;
    }), s);
    auto update = [s] {
        if (s->pending >= 0)
            return;
        JsonObject *np = S().nowPlaying();
        const double len = jnum(np, "length");
        const double pos = S().position();
        gtk_range_set_range(GTK_RANGE(s->scale), 0, std::max(1.0, len));
        gtk_range_set_value(GTK_RANGE(s->scale), pos);
        gtk_widget_set_sensitive(s->scale, len > 0 && jbool(S().currentZone(), "canSeek", true));
        gtk_label_set_text(GTK_LABEL(s->elapsed), np ? fmtTime(pos).c_str() : "");
        gtk_label_set_text(GTK_LABEL(s->remain), len > 0 ? ("-" + fmtTime(std::max(0.0, len - pos))).c_str() : "");
    };
    S().onEvent(box, "tick", [update](JsonObject *) { update(); });
    S().onEvent(box, "position", [update](JsonObject *) { update(); });
    S().watch(box, "nowPlaying", update);
    return box;
}

// --- zone popover ----------------------------------------------------------------------------
struct ZonePop {
    GtkWidget *pop, *box;
    std::string mode = "select";
    std::set<std::string> picked;
};

std::string stateText(const std::string &st)
{
    if (st == "playing")
        return "Playing";
    if (st == "paused")
        return "Paused";
    if (st == "loading")
        return "Loading…";
    return "Stopped";
}

void zonePopRebuild(ZonePop *z)
{
    clearChildren(z->box);
    Store &s = S();
    const std::string cur = s.propStr("currentZoneId");
    GtkWidget *head = label(z->mode == "transfer" ? "Transfer to…" : z->mode == "group" ? "Group zones" : "Zones", {"heading"});
    setMargins(head, 6, 6, 6, 6);
    gtk_box_append(GTK_BOX(z->box), head);
    GtkWidget *list = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_NONE);
    gtk_widget_add_css_class(list, "boxed-list");
    JsonArray *zones = s.propArr("zonesStable");
    for (guint i = 0; i < jlen(zones); ++i) {
        JsonObject *zo = jat(zones, i);
        const std::string id = jstr(zo, "id");
        const bool isCur = id == cur;
        if (z->mode == "transfer" && isCur)
            continue;
        std::vector<std::string> outs;
        for (guint k = 0; k < jlen(jarr(zo, "outputs")); ++k)
            outs.push_back(jstr(jat(jarr(zo, "outputs"), k), "id"));
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(zo, "name").c_str());
        JsonObject *np = jobj(zo, "nowPlaying");
        const std::string sub = np && !jstr(np, "title").empty() ? jstr(np, "title") + " · " + jstr(np, "artist") : stateText(jstr(zo, "state"));
        adw_action_row_set_subtitle(ADW_ACTION_ROW(row), sub.c_str());
        adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(row), 1);
        GtkWidget *icon = gtk_image_new_from_icon_name(jstr(zo, "device") == "computer" ? "computer-symbolic" : "audio-speakers-symbolic");
        adw_action_row_add_prefix(ADW_ACTION_ROW(row), icon);
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
        if (z->mode == "group") {
            GtkWidget *check = gtk_check_button_new();
            const bool ticked = !outs.empty() && std::all_of(outs.begin(), outs.end(), [z](const std::string &o) { return z->picked.count(o) > 0; });
            gtk_check_button_set_active(GTK_CHECK_BUTTON(check), ticked);
            gtk_widget_set_can_target(check, FALSE);
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), check);
            on(row, "activated", [z, outs, ticked] {
                for (const auto &o : outs) {
                    if (ticked)
                        z->picked.erase(o);
                    else
                        z->picked.insert(o);
                }
                zonePopRebuild(z);
            });
        } else {
            if (z->mode == "select") {
                const bool playing = jstr(zo, "state") == "playing";
                GtkWidget *pp = iconButton(playing ? "media-playback-pause-symbolic" : "media-playback-start-symbolic", playing ? "Pause" : "Play", {"flat", "circular"});
                gtk_widget_set_sensitive(pp, np != nullptr);
                onClick(pp, [id, isCur] {
                    if (!isCur)
                        S().setProp("currentZoneId", Jv(id));
                    S().call("playpause");
                });
                adw_action_row_add_suffix(ADW_ACTION_ROW(row), pp);
                if (isCur) {
                    GtkWidget *check = gtk_image_new_from_icon_name("object-select-symbolic");
                    gtk_widget_add_css_class(check, "accent");
                    adw_action_row_add_suffix(ADW_ACTION_ROW(row), check);
                }
            }
            on(row, "activated", [z, id] {
                if (z->mode == "transfer")
                    S().call("transfer", J{{"to", id}});
                else
                    S().setProp("currentZoneId", Jv(id));
                gtk_popover_popdown(GTK_POPOVER(z->pop));
            });
        }
        gtk_list_box_append(GTK_LIST_BOX(list), row);
    }
    gtk_box_append(GTK_BOX(z->box), list);

    JsonObject *raat = s.propObj("raatEndpoint");
    if (z->mode == "select" && jbool(raat, "compiled")) {
        GtkWidget *rl = gtk_list_box_new();
        gtk_list_box_set_selection_mode(GTK_LIST_BOX(rl), GTK_SELECTION_NONE);
        gtk_widget_add_css_class(rl, "boxed-list");
        GtkWidget *row = adw_switch_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), "This device (RAAT)");
        adw_action_row_set_subtitle(ADW_ACTION_ROW(row), jbool(raat, "running") ? ("Active · " + (jstr(raat, "backend").empty() ? std::string("pipewire") : jstr(raat, "backend"))).c_str() : "Off");
        adw_action_row_add_prefix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("audio-headphones-symbolic"));
        adw_switch_row_set_active(ADW_SWITCH_ROW(row), jbool(raat, "enabled"));
        on(row, "notify::active", [row] { S().call("setRaatEndpoint", J{{"enabled", bool(adw_switch_row_get_active(ADW_SWITCH_ROW(row)))}}); });
        gtk_list_box_append(GTK_LIST_BOX(rl), row);
        gtk_box_append(GTK_BOX(z->box), rl);
    }

    GtkWidget *btns = hbox(6);
    gtk_widget_set_halign(btns, GTK_ALIGN_END);
    gtk_widget_set_margin_top(btns, 6);
    JsonObject *cz = s.currentZone();
    if (z->mode == "select") {
        if (jlen(jarr(cz, "outputs")) > 1) {
            GtkWidget *b = gtk_button_new_with_label("Ungroup");
            onClick(b, [z] {
                S().call("ungroup");
                gtk_popover_popdown(GTK_POPOVER(z->pop));
            });
            gtk_box_append(GTK_BOX(btns), b);
        }
        GtkWidget *tr = gtk_button_new_with_label("Transfer");
        gtk_widget_set_sensitive(tr, jlen(zones) > 1 && cz);
        onClick(tr, [z] {
            z->mode = "transfer";
            zonePopRebuild(z);
        });
        gtk_box_append(GTK_BOX(btns), tr);
        GtkWidget *gr = gtk_button_new_with_label("Group zones");
        onClick(gr, [z] {
            z->mode = "group";
            z->picked.clear();
            JsonObject *cz = S().currentZone();
            for (guint k = 0; k < jlen(jarr(cz, "outputs")); ++k)
                z->picked.insert(jstr(jat(jarr(cz, "outputs"), k), "id"));
            zonePopRebuild(z);
        });
        gtk_box_append(GTK_BOX(btns), gr);
    } else {
        GtkWidget *cancel = gtk_button_new_with_label("Cancel");
        onClick(cancel, [z] {
            z->mode = "select";
            zonePopRebuild(z);
        });
        gtk_box_append(GTK_BOX(btns), cancel);
        if (z->mode == "group") {
            GtkWidget *save = gtk_button_new_with_label("Save");
            gtk_widget_add_css_class(save, "suggested-action");
            gtk_widget_set_sensitive(save, z->picked.size() > 1);
            onClick(save, [z] {
                S().call("group", J{{"outputs", Jv::strings(std::vector<std::string>(z->picked.begin(), z->picked.end()))}});
                gtk_popover_popdown(GTK_POPOVER(z->pop));
            });
            gtk_box_append(GTK_BOX(btns), save);
        }
    }
    gtk_box_append(GTK_BOX(z->box), btns);
}

// --- volume popover --------------------------------------------------------------------------

struct VolPop {
    GtkWidget *pop, *box;
    gint64 userUntil = 0;
};

void volPopRebuild(VolPop *v)
{
    if (g_get_monotonic_time() < v->userUntil)
        return;   // she is dragging a slider: don't rebuild under her pointer
    clearChildren(v->box);
    JsonObject *z = S().currentZone();
    GtkWidget *head = hbox(2);
    GtkWidget *name = label(jstr(z, "name"), {"heading"});
    gtk_label_set_ellipsize(GTK_LABEL(name), PANGO_ELLIPSIZE_END);
    gtk_widget_set_hexpand(name, TRUE);
    gtk_box_append(GTK_BOX(head), name);
    JsonObject *zs = S().propObj("zoneSettings");
    auto tool = [&](const char *icon, const char *tip, std::function<void()> fn) {
        GtkWidget *b = iconButton(icon, tip, {"flat", "circular"});
        onClick(b, [v, fn] {
            gtk_popover_popdown(GTK_POPOVER(v->pop));
            fn();
        });
        gtk_box_append(GTK_BOX(head), b);
        return b;
    };
    GtkWidget *sleep = tool(jbool(zs, "sleepOn") ? "night-light-symbolic" : "night-light-disabled-symbolic", "Sleep timer", openSleepTimer);
    if (jbool(zs, "sleepOn"))
        gtk_widget_add_css_class(sleep, "accent");
    GtkWidget *transfer = tool("send-to-symbolic", "Transfer zone", openTransfer);
    gtk_widget_set_sensitive(transfer, jlen(S().propArr("zones")) > 1);
    tool("emblem-system-symbolic", "Zone settings", openZoneSettings);
    gtk_box_append(GTK_BOX(v->box), head);

    JsonArray *outs = jarr(z, "outputs");
    for (guint i = 0; i < jlen(outs); ++i) {
        JsonObject *o = jat(outs, i);
        const std::string oid = jstr(o, "id");
        if (jlen(outs) > 1)
            gtk_box_append(GTK_BOX(v->box), label(jstr(o, "name"), {"dim-label", "caption-heading"}));
        GtkWidget *row = hbox(6);
        const bool hasVol = jbool(o, "hasVolume");
        GtkWidget *mute = iconButton(jbool(o, "muted") ? "audio-volume-muted-symbolic" : "audio-volume-high-symbolic", jbool(o, "muted") ? "Unmute" : "Mute", {"flat", "circular"});
        gtk_widget_set_sensitive(mute, hasVol);
        onClick(mute, [oid] { S().call("mute", J{{"output", oid}}); });
        gtk_box_append(GTK_BOX(row), mute);
        if (!hasVol) {
            GtkWidget *fixed = label("Volume control is fixed", {"dim-label"});
            gtk_widget_set_hexpand(fixed, TRUE);
            gtk_box_append(GTK_BOX(row), fixed);
        } else {
            const double mn = jnum(o, "min"), mx = jnum(o, "max", 100), step = std::max(0.5, jnum(o, "step", 1));
            GtkWidget *scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, mn, mx, step);
            gtk_scale_set_draw_value(GTK_SCALE(scale), FALSE);
            gtk_range_set_value(GTK_RANGE(scale), jnum(o, "volume"));
            gtk_widget_set_hexpand(scale, TRUE);
            gtk_widget_set_size_request(scale, 200, -1);
            GtkWidget *val = label(volumeText(o), {"numeric"}, 1.0f);
            gtk_widget_set_size_request(val, 64, -1);
            struct VolCtx {
                VolPop *v;
                std::string oid;
                GtkWidget *val;
                JsonObject *o;
                guint timer;
                double pending;
            };
            auto *ctx = new VolCtx{v, oid, val, json_object_ref(o), 0, 0};
            g_object_set_data_full(G_OBJECT(scale), "ctx", ctx, +[](gpointer p) {
                auto *c = static_cast<VolCtx *>(p);
                if (c->timer)
                    g_source_remove(c->timer);
                json_object_unref(c->o);
                delete c;
            });
            g_signal_connect(scale, "change-value", cb(+[](GtkRange *, GtkScrollType, double value, gpointer ud) -> gboolean {
                auto *c = static_cast<VolCtx *>(ud);
                c->v->userUntil = g_get_monotonic_time() + 800000;
                c->pending = value;
                J fake(c->o);
                fake.set("volume", value);
                gtk_label_set_text(GTK_LABEL(c->val), volumeText(fake.obj()).c_str());
                if (!c->timer)
                    c->timer = g_timeout_add(120, +[](gpointer ud) -> gboolean {
                        auto *c = static_cast<VolCtx *>(ud);
                        c->timer = 0;
                        S().call("volume", J{{"output", c->oid}, {"value", int(std::lround(c->pending))}});
                        return G_SOURCE_REMOVE;
                    }, c);
                return FALSE;
            }), ctx);
            gtk_box_append(GTK_BOX(row), scale);
            gtk_box_append(GTK_BOX(row), val);
        }
        gtk_box_append(GTK_BOX(v->box), row);
    }
    if (!jlen(outs))
        gtk_box_append(GTK_BOX(v->box), label("No zone selected", {"dim-label"}));

    gtk_box_append(GTK_BOX(v->box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
    GtkWidget *row = hbox(6);
    gtk_box_set_homogeneous(GTK_BOX(row), TRUE);
    auto wide = [&](const char *icon, const char *text, bool active, std::function<void()> fn) {
        GtkWidget *b = gtk_button_new();
        GtkWidget *c = adw_button_content_new();
        adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(c), icon);
        adw_button_content_set_label(ADW_BUTTON_CONTENT(c), text);
        gtk_button_set_child(GTK_BUTTON(b), c);
        if (active)
            gtk_widget_add_css_class(b, "suggested-action");
        onClick(b, [v, fn] {
            gtk_popover_popdown(GTK_POPOVER(v->pop));
            fn();
        });
        gtk_box_append(GTK_BOX(row), b);
    };
    bool anyDisplay = false;
    JsonArray *ds = S().propArr("displays");
    for (guint i = 0; i < jlen(ds); ++i)
        anyDisplay = anyDisplay || jbool(jat(ds, i), "activeOnCurrent");
    wide("tv-symbolic", "Displays", anyDisplay, openDisplays);
    wide("multimedia-volume-control-symbolic", "MUSE", jbool(S().propObj("zoneDsp"), "enabled"), openDsp);
    gtk_box_append(GTK_BOX(v->box), row);
}

} // namespace

GtkWidget *zoneButton(bool showName)
{
    GtkWidget *mb = gtk_menu_button_new();
    gtk_widget_set_valign(mb, GTK_ALIGN_CENTER);
    GtkWidget *content = adw_button_content_new();
    gtk_menu_button_set_child(GTK_MENU_BUTTON(mb), content);
    auto *z = new ZonePop;
    z->pop = gtk_popover_new();
    z->box = vbox(6);
    setMargins(z->box, 6);
    gtk_widget_set_size_request(z->box, 320, -1);
    gtk_popover_set_child(GTK_POPOVER(z->pop), z->box);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), z->pop);
    g_object_set_data_full(G_OBJECT(mb), "zonepop", z, +[](gpointer p) { delete static_cast<ZonePop *>(p); });
    on(z->pop, "show", [z] {
        z->mode = "select";
        zonePopRebuild(z);
    });
    auto update = [mb, content, z, showName] {
        JsonObject *cz = S().currentZone();
        const std::string name = cz ? jstr(cz, "name") : "No zone";
        adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(content), jstr(cz, "device") == "computer" ? "computer-symbolic" : "audio-speakers-symbolic");
        adw_button_content_set_label(ADW_BUTTON_CONTENT(content), showName ? name.c_str() : "");
        adw_button_content_set_can_shrink(ADW_BUTTON_CONTENT(content), TRUE);
        gtk_widget_set_tooltip_text(mb, name.c_str());
        if (gtk_widget_get_visible(z->pop))
            zonePopRebuild(z);
    };
    S().watchMany(mb, {"currentZone", "zonesStable", "raatEndpoint"}, update);
    return mb;
}

GtkWidget *volumeButton(bool showLabel)
{
    GtkWidget *mb = gtk_menu_button_new();
    gtk_widget_set_valign(mb, GTK_ALIGN_CENTER);
    GtkWidget *content = adw_button_content_new();
    gtk_menu_button_set_child(GTK_MENU_BUTTON(mb), content);
    auto *v = new VolPop;
    v->pop = gtk_popover_new();
    v->box = vbox(8);
    setMargins(v->box, 8);
    gtk_widget_set_size_request(v->box, 320, -1);
    gtk_popover_set_child(GTK_POPOVER(v->pop), v->box);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), v->pop);
    g_object_set_data_full(G_OBJECT(mb), "volpop", v, +[](gpointer p) { delete static_cast<VolPop *>(p); });
    on(v->pop, "show", [v] {
        v->userUntil = 0;
        volPopRebuild(v);
    });
    auto update = [mb, content, v, showLabel] {
        JsonObject *o = S().currentOutput();
        gtk_widget_set_sensitive(mb, o != nullptr);
        adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(content), volumeIcon(o));
        adw_button_content_set_label(ADW_BUTTON_CONTENT(content), showLabel ? volumeText(o).c_str() : "");
        gtk_widget_set_tooltip_text(mb, ("Volume " + volumeText(o)).c_str());
        if (gtk_widget_get_visible(v->pop))
            volPopRebuild(v);
    };
    S().watchMany(mb, {"currentZone", "zoneSettings", "displays", "zoneDsp"}, update);
    return mb;
}

// ============================================================================================
// zone dialogs
// ============================================================================================
namespace {
AdwDialog *simpleDialog(const char *title, int width, GtkWidget **contentOut)
{
    AdwDialog *dlg = adw_dialog_new();
    adw_dialog_set_title(dlg, title);
    adw_dialog_set_content_width(dlg, width);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    GtkWidget *page = adw_preferences_page_new();
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
    adw_dialog_set_child(dlg, tv);
    *contentOut = page;
    return dlg;
}

GtkWidget *toggleGroup(const std::vector<std::pair<std::string, std::string>> &opts)
{
    GtkWidget *g = adw_toggle_group_new();
    adw_toggle_group_set_homogeneous(ADW_TOGGLE_GROUP(g), TRUE);
    for (const auto &[text, name] : opts) {
        AdwToggle *t = adw_toggle_new();
        adw_toggle_set_label(t, text.c_str());
        adw_toggle_set_name(t, name.c_str());
        adw_toggle_group_add(ADW_TOGGLE_GROUP(g), t);
    }
    return g;
}

GtkWidget *groupWith(GtkWidget *page, const char *title, const char *description = nullptr)
{
    GtkWidget *g = adw_preferences_group_new();
    if (title)
        adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g), title);
    if (description)
        adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(g), description);
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g));
    return g;
}
} // namespace

void openTransfer()
{
    GtkWidget *page;
    AdwDialog *dlg = simpleDialog("Transfer to…", 400, &page);
    GtkWidget *g = groupWith(page, nullptr, esc("Move the queue and playback of " + jstr(S().currentZone(), "name") + " to another zone.").c_str());
    JsonArray *zones = S().propArr("zonesStable");
    const std::string cur = S().propStr("currentZoneId");
    for (guint i = 0; i < jlen(zones); ++i) {
        JsonObject *z = jat(zones, i);
        const std::string id = jstr(z, "id");
        if (id == cur)
            continue;
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(z, "name").c_str());
        adw_action_row_add_prefix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name(jstr(z, "device") == "computer" ? "computer-symbolic" : "audio-speakers-symbolic"));
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
        on(row, "activated", [dlg, id] {
            S().call("transfer", J{{"to", id}});
            adw_dialog_close(dlg);
        });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
    }
    app().present(dlg);
}

void openZoneSettings()
{
    GtkWidget *page;
    AdwDialog *dlg = simpleDialog("Zone settings", 440, &page);
    GtkWidget *g1 = groupWith(page, nullptr);
    GtkWidget *name = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(name), "Zone name");
    adw_entry_row_set_show_apply_button(ADW_ENTRY_ROW(name), TRUE);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g1), name);
    auto commit = [name] {
        const std::string n = gtk_editable_get_text(GTK_EDITABLE(name));
        const std::string cur = jstr(S().propObj("zoneSettings"), "name");
        if (!n.empty() && n != cur && g_object_get_data(G_OBJECT(name), "edited"))
            S().call("zoneSetting", J{{"key", "name"}, {"value", n}});
        g_object_set_data(G_OBJECT(name), "edited", nullptr);
    };
    on(name, "apply", commit);
    on(name, "changed", [name] {
        if (!g_object_get_data(G_OBJECT(name), "updating"))
            g_object_set_data(G_OBJECT(name), "edited", GINT_TO_POINTER(1));
    });
    on(dlg, "closed", commit);

    GtkWidget *g2 = groupWith(page, "Crossfade");
    GtkWidget *cross = toggleGroup({{"Off", "0"}, {"2 s", "2"}, {"4 s", "4"}, {"6 s", "6"}, {"8 s", "8"}, {"10 s", "10"}});
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g2), cross);
    GtkWidget *g3 = groupWith(page, "Volume leveling");
    GtkWidget *lev = toggleGroup({{"Off", "0"}, {"Track", "1"}, {"Album", "2"}, {"Auto", "3"}});
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g3), lev);

    auto *updating = new bool(false);
    g_object_set_data_full(G_OBJECT(page), "upd", updating, +[](gpointer p) { delete static_cast<bool *>(p); });
    on(cross, "notify::active-name", [cross, updating] {
        if (!*updating)
            S().call("zoneSetting", J{{"key", "crossfade"}, {"value", atoi(adw_toggle_group_get_active_name(ADW_TOGGLE_GROUP(cross)))}});
    });
    on(lev, "notify::active-name", [lev, updating] {
        if (!*updating)
            S().call("zoneSetting", J{{"key", "leveling"}, {"value", atoi(adw_toggle_group_get_active_name(ADW_TOGGLE_GROUP(lev)))}});
    });
    S().watch(page, "zoneSettings", [name, cross, lev, updating] {
        JsonObject *zs = S().propObj("zoneSettings");
        *updating = true;
        if (!g_object_get_data(G_OBJECT(name), "edited")) {
            g_object_set_data(G_OBJECT(name), "updating", GINT_TO_POINTER(1));
            gtk_editable_set_text(GTK_EDITABLE(name), jstr(zs, "name").c_str());
            g_object_set_data(G_OBJECT(name), "updating", nullptr);
        }
        adw_toggle_group_set_active_name(ADW_TOGGLE_GROUP(cross), std::to_string(jint(zs, "crossfade", 0)).c_str());
        adw_toggle_group_set_active_name(ADW_TOGGLE_GROUP(lev), std::to_string(jint(zs, "leveling", 0)).c_str());
        *updating = false;
    });
    app().present(dlg);
}

void openSleepTimer()
{
    GtkWidget *page;
    AdwDialog *dlg = simpleDialog("Sleep timer", 440, &page);
    GtkWidget *g = groupWith(page, nullptr);
    GtkWidget *box = vbox(12);
    GtkWidget *text = label("", {"dim-label"});
    GtkWidget *tg = toggleGroup({{"15 min", "15"}, {"30 min", "30"}, {"45 min", "45"}, {"1 hr", "60"}, {"2 hrs", "120"}});
    GtkWidget *off = gtk_button_new_with_label("Turn off");
    gtk_widget_add_css_class(off, "pill");
    gtk_widget_set_halign(off, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(box), text);
    gtk_box_append(GTK_BOX(box), tg);
    gtk_box_append(GTK_BOX(box), off);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), box);
    auto *updating = new bool(false);
    g_object_set_data_full(G_OBJECT(box), "upd", updating, +[](gpointer p) { delete static_cast<bool *>(p); });
    on(tg, "notify::active-name", [tg, updating] {
        const char *n = adw_toggle_group_get_active_name(ADW_TOGGLE_GROUP(tg));
        if (!*updating && n)
            S().call("zoneSetting", J{{"key", "sleep"}, {"value", atoi(n)}});
    });
    onClick(off, [] { S().call("zoneSetting", J{{"key", "sleep"}, {"value", 0}}); });
    S().watch(box, "zoneSettings", [text, tg, off, updating] {
        JsonObject *zs = S().propObj("zoneSettings");
        const bool onTimer = jbool(zs, "sleepOn");
        std::string t = "Playback stops after:";
        if (onTimer) {
            const std::string until = jstr(zs, "sleepUntil");
            GDateTime *dt = until.empty() ? nullptr : g_date_time_new_from_iso8601(until.c_str(), nullptr);
            if (dt) {
                GDateTime *local = g_date_time_to_local(dt);
                gchar *f = g_date_time_format(local, "%H:%M");
                t = std::string("Stops at ") + f + ".";
                g_free(f);
                g_date_time_unref(local);
                g_date_time_unref(dt);
            }
        }
        gtk_label_set_text(GTK_LABEL(text), t.c_str());
        gtk_widget_set_visible(off, onTimer);
        *updating = true;
        adw_toggle_group_set_active(ADW_TOGGLE_GROUP(tg), GTK_INVALID_LIST_POSITION);
        if (onTimer)
            adw_toggle_group_set_active_name(ADW_TOGGLE_GROUP(tg), std::to_string(jint(zs, "sleepMinutes", 0)).c_str());
        *updating = false;
    });
    app().present(dlg);
}

void openDisplays()
{
    GtkWidget *page;
    AdwDialog *dlg = simpleDialog("Displays", 480, &page);
    GtkWidget *g = groupWith(page, nullptr);
    GtkWidget *g2 = groupWith(page, nullptr);
    S().watchMany(page, {"displays", "currentZone", "webDisplayUrl", "artBase"}, [g, g2] {
        JsonObject *cz = S().currentZone();
        adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(g), cz ? esc("Send now playing from " + jstr(cz, "name") + " to a display.").c_str() : nullptr);
        // Rebuild the rows (preferences groups own their rows: remove them one by one).
        for (GtkWidget *w : {g, g2}) {
            auto *rows = static_cast<std::vector<GtkWidget *> *>(g_object_get_data(G_OBJECT(w), "rows"));
            if (rows) {
                for (GtkWidget *r : *rows)
                    adw_preferences_group_remove(ADW_PREFERENCES_GROUP(w), r);
                rows->clear();
            } else {
                rows = new std::vector<GtkWidget *>;
                g_object_set_data_full(G_OBJECT(w), "rows", rows, +[](gpointer p) { delete static_cast<std::vector<GtkWidget *> *>(p); });
            }
        }
        auto *rows = static_cast<std::vector<GtkWidget *> *>(g_object_get_data(G_OBJECT(g), "rows"));
        JsonArray *ds = S().propArr("displays");
        for (guint i = 0; i < jlen(ds); ++i) {
            JsonObject *d = jat(ds, i);
            GtkWidget *row = adw_switch_row_new();
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(d, "name").c_str());
            const std::string type = jstr(d, "type");
            std::string sub = jbool(d, "activeOnCurrent") ? "Showing now · " + type
                            : !jstr(d, "activeZoneName").empty() ? "Showing " + jstr(d, "activeZoneName") + " · " + type : type;
            adw_action_row_set_subtitle(ADW_ACTION_ROW(row), esc(sub).c_str());
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name(type == "Chromecast" ? "video-display-symbolic" : "tv-symbolic"));
            adw_switch_row_set_active(ADW_SWITCH_ROW(row), jbool(d, "activeOnCurrent"));
            const std::string oid = jstr(d, "oid");
            on(row, "notify::active", [row, oid] { S().call("setDisplayActive", J{{"oid", oid}, {"active", bool(adw_switch_row_get_active(ADW_SWITCH_ROW(row)))}}); });
            adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
            rows->push_back(row);
        }
        if (!jlen(ds)) {
            GtkWidget *row = adw_action_row_new();
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), "No displays found. Open the Web display URL below in a browser or enable a Chromecast in Roon.");
            adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
            rows->push_back(row);
        }
        std::string url = S().propStr("webDisplayUrl");
        if (url.empty()) {
            const std::string base = S().propStr("artBase");
            GUri *u = base.empty() ? nullptr : g_uri_parse(base.c_str(), G_URI_FLAGS_NONE, nullptr);
            if (u) {
                url = std::string(g_uri_get_scheme(u)) + "://" + (g_uri_get_host(u) ? g_uri_get_host(u) : "") + ":" +
                      std::to_string(g_uri_get_port(u) > 0 ? g_uri_get_port(u) : 9330) + "/display/";
                g_uri_unref(u);
            }
        }
        auto *rows2 = static_cast<std::vector<GtkWidget *> *>(g_object_get_data(G_OBJECT(g2), "rows"));
        if (!url.empty()) {
            GtkWidget *row = adw_action_row_new();
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), "Web display URL");
            adw_action_row_set_subtitle(ADW_ACTION_ROW(row), esc(url).c_str());
            adw_action_row_set_subtitle_selectable(ADW_ACTION_ROW(row), TRUE);
            GtkWidget *open = gtk_button_new_with_label("Open");
            gtk_widget_set_valign(open, GTK_ALIGN_CENTER);
            onClick(open, [url] { app().openUri(url); });
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), open);
            adw_preferences_group_add(ADW_PREFERENCES_GROUP(g2), row);
            rows2->push_back(row);
        }
    });
    app().present(dlg);
}

void openDsp()
{
    S().call("loadZoneDsp");
    GtkWidget *page;
    AdwDialog *dlg = simpleDialog("MUSE", 540, &page);
    adw_dialog_set_content_height(dlg, 620);
    GtkWidget *holder = vbox(18);
    GtkWidget *g = groupWith(page, nullptr);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), holder);
    S().watchMany(holder, {"zoneDsp", "currentZone"}, [dlg, holder] {
        clearChildren(holder);
        JsonObject *dsp = S().propObj("zoneDsp");
        JsonObject *sp = jobj(dsp, "signalPath");
        adw_dialog_set_title(dlg, ("MUSE · " + (jstr(S().currentZone(), "name").empty() ? std::string("Zone") : jstr(S().currentZone(), "name"))).c_str());
        GtkWidget *top = hbox(12);
        const double speed = jnum(sp, "processingSpeed");
        if (speed > 0) {
            char buf[64];
            g_snprintf(buf, sizeof buf, "Processing speed %.1f×", speed);
            gtk_box_append(GTK_BOX(top), label(buf, {"dim-label"}));
        }
        gtk_box_append(GTK_BOX(top), spacer());
        if (!jstr(sp, "quality").empty()) {
            GtkWidget *q = label(jstr(sp, "quality"), {"quality-chip"});
            if (jstr(sp, "quality") == "Lossless")
                gtk_widget_add_css_class(q, "lossless");
            gtk_box_append(GTK_BOX(top), q);
        }
        gtk_box_append(GTK_BOX(holder), top);

        JsonArray *steps = jarr(sp, "steps");
        if (jlen(steps)) {
            gtk_box_append(GTK_BOX(holder), label("Signal path", {"heading"}));
            GtkWidget *list = gtk_list_box_new();
            gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_NONE);
            gtk_widget_add_css_class(list, "boxed-list");
            for (guint i = 0; i < jlen(steps); ++i) {
                JsonObject *st = jat(steps, i);
                GtkWidget *row = adw_action_row_new();
                adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
                adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(st, "title").c_str());
                if (!jstr(st, "detail").empty())
                    adw_action_row_set_subtitle(ADW_ACTION_ROW(row), jstr(st, "detail").c_str());
                GtkWidget *dot = label("●", {"signal-dot"});
                const std::string q = jstr(st, "quality");
                gtk_widget_add_css_class(dot, q == "Lossless" ? "lossless" : q == "Enhanced" ? "enhanced" : "dim-label");
                gtk_widget_set_tooltip_text(dot, q.c_str());
                adw_action_row_add_prefix(ADW_ACTION_ROW(row), dot);
                gtk_list_box_append(GTK_LIST_BOX(list), row);
            }
            gtk_box_append(GTK_BOX(holder), list);
        }
        if (jbool(dsp, "loading")) {
            gtk_box_append(GTK_BOX(holder), label("Loading MUSE settings…", {"dim-label"}));
            return;
        }
        if (!jbool(dsp, "supported")) {
            if (!jlen(steps))
                gtk_box_append(GTK_BOX(holder), label("No active audio device DSP configuration for this zone.", {"dim-label"}));
            return;
        }
        GtkWidget *ml = gtk_list_box_new();
        gtk_list_box_set_selection_mode(GTK_LIST_BOX(ml), GTK_SELECTION_NONE);
        gtk_widget_add_css_class(ml, "boxed-list");
        GtkWidget *master = adw_switch_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(master), "Enable MUSE");
        if (!jstr(dsp, "activePreset").empty())
            adw_action_row_set_subtitle(ADW_ACTION_ROW(master), esc("Preset: " + jstr(dsp, "activePreset")).c_str());
        adw_switch_row_set_active(ADW_SWITCH_ROW(master), jbool(dsp, "enabled"));
        on(master, "notify::active", [master] { S().call("setDspEnabled", J{{"on", bool(adw_switch_row_get_active(ADW_SWITCH_ROW(master)))}}); });
        gtk_list_box_append(GTK_LIST_BOX(ml), master);
        gtk_box_append(GTK_BOX(holder), ml);

        JsonArray *presets = jarr(dsp, "presets");
        if (jlen(presets)) {
            gtk_box_append(GTK_BOX(holder), label("Presets", {"heading"}));
            GtkWidget *wrap = adw_wrap_box_new();
            adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(wrap), 6);
            adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(wrap), 6);
            for (guint i = 0; i < jlen(presets); ++i) {
                JsonObject *p = jat(presets, i);
                GtkWidget *b = gtk_toggle_button_new_with_label(jstr(p, "name").c_str());
                gtk_widget_add_css_class(b, "pill-small");
                gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(b), jstr(p, "name") == jstr(dsp, "activePreset"));
                const std::string oid = jstr(p, "oid");
                onClick(b, [oid] { S().call("loadDspPreset", J{{"oid", oid}}); });
                adw_wrap_box_append(ADW_WRAP_BOX(wrap), b);
            }
            gtk_box_append(GTK_BOX(holder), wrap);
        }
        JsonArray *items = jarr(dsp, "items");
        if (jlen(items)) {
            gtk_box_append(GTK_BOX(holder), label("Filters", {"heading"}));
            GtkWidget *list = gtk_list_box_new();
            gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_NONE);
            gtk_widget_add_css_class(list, "boxed-list");
            for (guint i = 0; i < jlen(items); ++i) {
                JsonObject *it = jat(items, i);
                GtkWidget *row = adw_switch_row_new();
                adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
                adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(it, "name").c_str());
                adw_switch_row_set_active(ADW_SWITCH_ROW(row), jbool(it, "enabled"));
                gtk_widget_set_sensitive(row, jbool(it, "canToggle"));
                const std::string oid = jstr(it, "oid");
                on(row, "notify::active", [row, oid] { S().call("setDspItemEnabled", J{{"oid", oid}, {"on", bool(adw_switch_row_get_active(ADW_SWITCH_ROW(row)))}}); });
                gtk_list_box_append(GTK_LIST_BOX(list), row);
            }
            gtk_box_append(GTK_BOX(holder), list);
        }
    });
    app().present(dlg);
}

// ============================================================================================
// Now Playing pages
// ============================================================================================
namespace {

// --- queue -------------------------------------------------------------------------------------
struct QueueView {
    GtkWidget *root, *list, *scroll, *jump;
    bool autoScrolling = false;
    bool userScrolled = false;
    std::string currentId;
};

int queueCurrent()
{
    Model *m = S().model("queue");
    for (int i = 0; i < m->count(); ++i)
        if (jbool(m->row(i), "current"))
            return i;
    return -1;
}

std::string remainingText()
{
    Model *m = S().model("queue");
    const int at = std::max(0, queueCurrent());
    int n = 0;
    double secs = 0;
    for (int i = at; i < m->count(); ++i) {
        ++n;
        secs += jnum(m->row(i), "length");
    }
    return (n == 1 ? std::string("1 track") : std::to_string(n) + " tracks") + " remaining (" + fmtTime(secs) + ")";
}

void queueJump(QueueView *q)
{
    const int i = queueCurrent();
    if (i < 0)
        return;
    q->autoScrolling = true;
    // Roon opens the queue at the playing track with a little of what played above it: scroll so
    // the target row lands at the bottom and the playing one sits two rows from the top.
    GtkAdjustment *adj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(q->scroll));
    const int visible = std::max(3, int(gtk_adjustment_get_page_size(adj) / 52.0));
    const int last = S().model("queue")->count() - 1;
    gtk_list_view_scroll_to(GTK_LIST_VIEW(q->list), guint(std::min(last, i + visible - 3)), GTK_LIST_SCROLL_NONE, nullptr);
    q->userScrolled = false;
    gtk_widget_set_visible(q->jump, FALSE);
    g_timeout_add_once(400, +[](gpointer ud) { static_cast<QueueView *>(ud)->autoScrolling = false; }, q);
}

struct QRow {
    GtkWidget *box, *cover, *bars, *title, *sub, *len, *more, *handle;
    std::string id;
};

GtkWidget *queuePage()
{
    auto *q = new QueueView;
    q->root = vbox(6);
    g_object_set_data_full(G_OBJECT(q->root), "q", q, +[](gpointer p) { delete static_cast<QueueView *>(p); });

    GtkWidget *bar = hbox(4);
    setMargins(bar, 0, 6, 0, 6);
    GtkWidget *count = label("", {"dim-label", "caption"});
    gtk_widget_set_hexpand(count, TRUE);
    gtk_label_set_ellipsize(GTK_LABEL(count), PANGO_ELLIPSIZE_END);
    gtk_box_append(GTK_BOX(bar), count);
    GtkWidget *loop = gtk_toggle_button_new();
    gtk_button_set_icon_name(GTK_BUTTON(loop), "media-playlist-repeat-symbolic");
    gtk_widget_add_css_class(loop, "flat");
    GtkWidget *shuf = gtk_toggle_button_new();
    gtk_button_set_icon_name(GTK_BUTTON(shuf), "media-playlist-shuffle-symbolic");
    gtk_widget_add_css_class(shuf, "flat");
    gtk_widget_set_tooltip_text(shuf, "Shuffle");
    GtkWidget *more = iconButton("view-more-symbolic", "Queue", {"flat"});
    onClick(more, [more] { openItemMenu(more, "queueAll", "", J()); });
    gtk_box_append(GTK_BOX(bar), loop);
    gtk_box_append(GTK_BOX(bar), shuf);
    gtk_box_append(GTK_BOX(bar), more);
    gtk_box_append(GTK_BOX(q->root), bar);
    // A toggle shows the zone's state; clicking asks Roon for the other state (the click's own
    // toggling is undone, the zone update sets it).
    g_signal_connect(loop, "clicked", cb(+[](GtkButton *b, gpointer) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(b), !gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(b)));
        S().call("loop", J{{"mode", loopNext(jstr(S().currentZone(), "loop"))}});
    }), nullptr);
    g_signal_connect(shuf, "clicked", cb(+[](GtkButton *b, gpointer) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(b), !gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(b)));
        S().call("shuffle", J{{"on", !jbool(S().currentZone(), "shuffle")}});
    }), nullptr);

    // list
    GtkListItemFactory *f = gtk_signal_list_item_factory_new();
    g_signal_connect(f, "setup", cb(+[](GtkSignalListItemFactory *, GObject *obj, gpointer) {
        auto *r = new QRow;
        r->box = hbox(12);
        gtk_widget_add_css_class(r->box, "queue-row");
        setMargins(r->box, 6, 4, 6, 8);
        GtkWidget *ov = gtk_overlay_new();
        r->cover = cover("", 40);
        gtk_overlay_set_child(GTK_OVERLAY(ov), r->cover);
        r->bars = nowPlayingBars();
        gtk_widget_add_css_class(r->bars, "on-cover");
        gtk_overlay_add_overlay(GTK_OVERLAY(ov), r->bars);
        gtk_box_append(GTK_BOX(r->box), ov);
        GtkWidget *text = vbox(0);
        gtk_widget_set_hexpand(text, TRUE);
        gtk_widget_set_valign(text, GTK_ALIGN_CENTER);
        r->title = label("", {"queue-title"});
        gtk_label_set_ellipsize(GTK_LABEL(r->title), PANGO_ELLIPSIZE_END);
        gtk_label_set_max_width_chars(GTK_LABEL(r->title), 1);
        r->sub = label("", {"dim-label", "caption"});
        gtk_label_set_ellipsize(GTK_LABEL(r->sub), PANGO_ELLIPSIZE_END);
        gtk_label_set_max_width_chars(GTK_LABEL(r->sub), 1);
        gtk_box_append(GTK_BOX(text), r->title);
        gtk_box_append(GTK_BOX(text), r->sub);
        gtk_box_append(GTK_BOX(r->box), text);
        r->len = label("", {"dim-label", "caption", "numeric"}, 1.0f);
        gtk_box_append(GTK_BOX(r->box), r->len);
        r->more = iconButton("view-more-horizontal-symbolic", "More", {"flat", "circular"});
        gtk_box_append(GTK_BOX(r->box), r->more);
        r->handle = gtk_image_new_from_icon_name("list-drag-handle-symbolic");
        gtk_widget_add_css_class(r->handle, "dim-label");
        gtk_widget_set_cursor_from_name(r->handle, "grab");
        gtk_box_append(GTK_BOX(r->box), r->handle);
        g_object_set_data_full(G_OBJECT(r->box), "qrow", r, +[](gpointer p) { delete static_cast<QRow *>(p); });
        onClick(r->more, [r] {
            Model *m = S().model("queue");
            for (int i = 0; i < m->count(); ++i) {
                JsonObject *o = m->row(i);
                if (jstr(o, "id") == r->id) {
                    openItemMenu(r->more, "queue", r->id, J{{"title", jstr(o, "title")}, {"subtitle", jstr(o, "artist")}, {"image", jstr(o, "image")}, {"current", jbool(o, "current")}});
                    return;
                }
            }
        });
        // Drag a row by its handle and drop it on another (Roon's queue reorder).
        GtkDragSource *src = gtk_drag_source_new();
        gtk_drag_source_set_actions(src, GDK_ACTION_MOVE);
        g_signal_connect(src, "prepare", cb(+[](GtkDragSource *, double, double, gpointer ud) -> GdkContentProvider * {
            auto *r = static_cast<QRow *>(ud);
            if (r->id.empty() || !gtk_widget_get_visible(r->handle))
                return nullptr;
            GValue v = G_VALUE_INIT;
            g_value_init(&v, G_TYPE_STRING);
            g_value_set_string(&v, r->id.c_str());
            GdkContentProvider *p = gdk_content_provider_new_for_value(&v);
            g_value_unset(&v);
            return p;
        }), r);
        gtk_widget_add_controller(r->handle, GTK_EVENT_CONTROLLER(src));
        GtkDropTarget *drop = gtk_drop_target_new(G_TYPE_STRING, GDK_ACTION_MOVE);
        g_signal_connect(drop, "drop", cb(+[](GtkDropTarget *, const GValue *value, double, double, gpointer ud) -> gboolean {
            auto *r = static_cast<QRow *>(ud);
            const char *from = g_value_get_string(value);
            if (!from || r->id.empty() || r->id == from)
                return FALSE;
            S().call("moveQueueItem", J{{"id", from}, {"on", r->id}});
            return TRUE;
        }), r);
        gtk_widget_add_controller(r->box, GTK_EVENT_CONTROLLER(drop));
        gtk_list_item_set_child(GTK_LIST_ITEM(obj), r->box);
    }), nullptr);
    g_signal_connect(f, "bind", cb(+[](GtkSignalListItemFactory *, GObject *obj, gpointer) {
        auto *item = GTK_LIST_ITEM(obj);
        auto *r = static_cast<QRow *>(g_object_get_data(G_OBJECT(gtk_list_item_get_child(item)), "qrow"));
        JsonObject *o = loom_row_get(LOOM_ROW(gtk_list_item_get_item(item)));
        r->id = jstr(o, "id");
        const bool current = jbool(o, "current"), played = jbool(o, "played"), radio = jbool(o, "fromRadio");
        gtk_label_set_text(GTK_LABEL(r->title), jstr(o, "title").c_str());
        std::string sub = current ? "Now playing · " + jstr(o, "artist") : jstr(o, "artist");
        const std::string who = radio ? "Roon Radio" : (!jstr(o, "addedBy").empty() ? "Added by " + jstr(o, "addedBy") : "");
        if (!who.empty())
            sub += " · " + who;
        gtk_label_set_text(GTK_LABEL(r->sub), sub.c_str());
        gtk_label_set_text(GTK_LABEL(r->len), fmtTime(jnum(o, "length")).c_str());
        coverSetKey(r->cover, jstr(o, "image"));
        gtk_widget_set_visible(r->bars, current);
        gtk_image_set_from_icon_name(GTK_IMAGE(r->handle), radio ? "loom-radio-symbolic" : "list-drag-handle-symbolic");
        gtk_widget_set_visible(r->handle, !current);
        gtk_widget_set_tooltip_text(r->handle, radio ? "Roon Radio" : "Drag to reorder");
        gtk_widget_set_visible(r->more, o != nullptr);
        if (played)
            gtk_widget_add_css_class(r->box, "played");
        else
            gtk_widget_remove_css_class(r->box, "played");
        if (current)
            gtk_widget_add_css_class(r->box, "current");
        else
            gtk_widget_remove_css_class(r->box, "current");
    }), nullptr);
    GtkListItemFactory *hf = gtk_signal_list_item_factory_new();
    g_signal_connect(hf, "setup", cb(+[](GtkSignalListItemFactory *, GObject *obj, gpointer) {
        GtkWidget *l = label("", {"heading", "dim-label"});
        setMargins(l, 12, 8, 4, 8);
        gtk_list_header_set_child(GTK_LIST_HEADER(obj), l);
    }), nullptr);
    g_signal_connect(hf, "bind", cb(+[](GtkSignalListItemFactory *, GObject *obj, gpointer) {
        auto *h = GTK_LIST_HEADER(obj);
        JsonObject *o = loom_row_get(LOOM_ROW(gtk_list_header_get_item(h)));
        gtk_label_set_text(GTK_LABEL(gtk_list_header_get_child(h)), jbool(o, "played") ? "Played" : ("Up next · " + remainingText()).c_str());
    }), nullptr);
    GtkSelectionModel *sel = GTK_SELECTION_MODEL(gtk_no_selection_new(G_LIST_MODEL(g_object_ref(S().list("queue", "played")))));
    q->list = gtk_list_view_new(sel, f);
    gtk_list_view_set_header_factory(GTK_LIST_VIEW(q->list), hf);
    g_object_unref(hf);
    gtk_list_view_set_single_click_activate(GTK_LIST_VIEW(q->list), TRUE);
    gtk_widget_add_css_class(q->list, "queue-list");
    gtk_widget_add_css_class(q->list, "navigation-sidebar");
    g_signal_connect(q->list, "activate", cb(+[](GtkListView *, guint pos, gpointer) {
        const std::string id = jstr(S().model("queue")->row(int(pos)), "id");
        if (!id.empty())
            S().call("queueFrom", J{{"id", id}});
    }), nullptr);
    q->scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(q->scroll), q->list);
    gtk_widget_set_vexpand(q->scroll, TRUE);
    GtkWidget *ov = gtk_overlay_new();
    gtk_overlay_set_child(GTK_OVERLAY(ov), q->scroll);
    q->jump = gtk_button_new_with_label("Jump to now playing");
    addClasses(q->jump, {"pill", "osd"});
    gtk_widget_set_halign(q->jump, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(q->jump, GTK_ALIGN_END);
    gtk_widget_set_margin_bottom(q->jump, 12);
    gtk_widget_set_visible(q->jump, FALSE);
    onClick(q->jump, [q] { queueJump(q); });
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), q->jump);
    GtkWidget *empty = statusPage("view-list-symbolic", "The queue is empty", "Play something to start the queue.");
    GtkWidget *stack = stateStack(ov, empty);
    gtk_box_append(GTK_BOX(q->root), stack);
    // Her own scrolling (wheel, touchpad) stops following the playing track until she jumps back.
    GtkEventController *qsc = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_VERTICAL);
    gtk_event_controller_set_propagation_phase(qsc, GTK_PHASE_CAPTURE);
    on(qsc, "scroll-begin", [q] {
        q->userScrolled = true;
        gtk_widget_set_visible(q->jump, queueCurrent() >= 0);
    });
    g_signal_connect(qsc, "scroll", cb(+[](GtkEventControllerScroll *, double, double, gpointer ud) -> gboolean {
        auto *q = static_cast<QueueView *>(ud);
        q->userScrolled = true;
        gtk_widget_set_visible(q->jump, queueCurrent() >= 0);
        return FALSE;
    }), q);
    gtk_widget_add_controller(q->scroll, qsc);

    // Roon Radio (Roon's own switch at the bottom of the queue).
    GtkWidget *rl = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(rl), GTK_SELECTION_NONE);
    gtk_widget_add_css_class(rl, "boxed-list");
    setMargins(rl, 6, 6, 6, 6);
    GtkWidget *radio = adw_switch_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(radio), "Roon Radio");
    adw_action_row_set_subtitle(ADW_ACTION_ROW(radio), "Keeps the music going when the queue ends");
    adw_action_row_add_prefix(ADW_ACTION_ROW(radio), gtk_image_new_from_icon_name("loom-radio-symbolic"));
    gtk_list_box_append(GTK_LIST_BOX(rl), radio);
    gtk_box_append(GTK_BOX(q->root), rl);
    auto *radioUpdating = new bool(false);
    g_object_set_data_full(G_OBJECT(radio), "upd", radioUpdating, +[](gpointer p) { delete static_cast<bool *>(p); });
    on(radio, "notify::active", [radio, radioUpdating] {
        if (!*radioUpdating)
            S().call("radio", J{{"on", bool(adw_switch_row_get_active(ADW_SWITCH_ROW(radio)))}});
    });

    S().watch(q->root, "currentZone", [loop, shuf, radio, radioUpdating] {
        JsonObject *z = S().currentZone();
        const std::string lp = jstr(z, "loop");
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(loop), !lp.empty() && lp != "disabled");
        gtk_button_set_icon_name(GTK_BUTTON(loop), lp == "loop_one" ? "media-playlist-repeat-song-symbolic" : "media-playlist-repeat-symbolic");
        gtk_widget_set_tooltip_text(loop, lp == "loop_one" ? "Loop one" : lp == "loop" ? "Loop" : "Loop off");
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(shuf), jbool(z, "shuffle"));
        *radioUpdating = true;
        adw_switch_row_set_active(ADW_SWITCH_ROW(radio), jbool(z, "radio"));
        *radioUpdating = false;
    });
    auto modelUpdate = [q, stack, count](const ModelChange &c) {
        Model *m = S().model("queue");
        if (c.reset)
            S().ensureAll("queue");
        stateSet(stack, m->count() > 0 ? "content" : (m->known ? "empty" : "loading"));
        gtk_label_set_text(GTK_LABEL(count), m->count() > 0 && queueCurrent() >= 0 ? remainingText().c_str() : "");
        const int cur = queueCurrent();
        const std::string id = cur >= 0 ? jstr(m->row(cur), "id") : "";
        if (id != q->currentId) {
            q->currentId = id;
            if (!q->userScrolled && cur >= 0)
                g_idle_add_once(+[](gpointer ud) { queueJump(static_cast<QueueView *>(ud)); }, q);
        }
    };
    S().watchModel(q->root, "queue", modelUpdate);
    S().ensureAll("queue");
    modelUpdate(ModelChange{false, 0, 0, 0});
    on(q->root, "map", [q] {
        q->userScrolled = false;
        g_idle_add_once(+[](gpointer ud) { queueJump(static_cast<QueueView *>(ud)); }, q);
    });
    return q->root;
}

// --- lyrics ------------------------------------------------------------------------------------
struct LyricsView {
    GtkWidget *root, *stack, *scroll, *list, *plain, *source;
    std::vector<LyricLine> lines;
    std::vector<GtkWidget *> rows;
    int cur = -2;
    gint64 userUntil = 0;
    bool autoScroll = false;
};

void lyricsFollow(LyricsView *l, bool force)
{
    if (l->lines.empty())
        return;
    const int idx = lyricIndexAt(l->lines, gint64(S().position() * 1000.0) + 150);
    if (idx == l->cur && !force)
        return;
    l->cur = idx;
    for (size_t i = 0; i < l->rows.size(); ++i) {
        GtkWidget *r = l->rows[i];
        for (const char *c : {"d0", "d1", "d2", "d3"})
            gtk_widget_remove_css_class(r, c);
        const int d = idx < 0 ? 3 : std::min(3, std::abs(int(i) - idx));
        gtk_widget_add_css_class(r, (std::string("d") + std::to_string(d)).c_str());
    }
    if (idx < 0 || g_get_monotonic_time() < l->userUntil)
        return;
    GtkWidget *row = l->rows[size_t(idx)];
    graphene_rect_t b;
    if (!gtk_widget_compute_bounds(row, l->list, &b))
        return;
    GtkAdjustment *adj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(l->scroll));
    const double target = b.origin.y + b.size.height / 2 - gtk_adjustment_get_page_size(adj) * 0.4;
    l->autoScroll = true;
    scrollTo(adj, l->scroll, target, 450);
    g_timeout_add_once(500, +[](gpointer ud) { static_cast<LyricsView *>(ud)->autoScroll = false; }, l);
}

void lyricsRebuild(LyricsView *l)
{
    l->lines = parseLrc(S().lyricsLrc());
    l->rows.clear();
    l->cur = -2;
    clearChildren(l->list);
    const std::string plain = S().lyricsPlain();
    for (size_t i = 0; i < l->lines.size(); ++i) {
        GtkWidget *row = gtk_list_box_row_new();
        gtk_widget_add_css_class(row, "lyric-row");
        GtkWidget *lab = label(l->lines[i].text.empty() ? "♪" : l->lines[i].text, {"lyric-line"});
        gtk_label_set_wrap(GTK_LABEL(lab), TRUE);
        gtk_label_set_wrap_mode(GTK_LABEL(lab), PANGO_WRAP_WORD_CHAR);
        gtk_label_set_max_width_chars(GTK_LABEL(lab), 1);
        gtk_widget_set_hexpand(lab, TRUE);
        gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), lab);
        g_object_set_data(G_OBJECT(row), "ms", GINT_TO_POINTER(int(l->lines[i].ms)));
        gtk_list_box_append(GTK_LIST_BOX(l->list), row);
        l->rows.push_back(row);
    }
    gtk_label_set_text(GTK_LABEL(l->plain), plain.c_str());
    const std::string src = S().lyricsSource();
    gtk_label_set_text(GTK_LABEL(l->source), src.empty() ? "" : ("Lyrics from " + src).c_str());
    gtk_widget_set_visible(l->source, !src.empty() && (!l->lines.empty() || !plain.empty()));
    stateSet(l->stack, !l->lines.empty() ? "content" : !plain.empty() ? "plain" : "empty");
    lyricsFollow(l, true);
}

GtkWidget *lyricsPage()
{
    auto *l = new LyricsView;
    l->root = vbox(0);
    g_object_set_data_full(G_OBJECT(l->root), "l", l, +[](gpointer p) { delete static_cast<LyricsView *>(p); });
    l->list = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(l->list), GTK_SELECTION_NONE);
    gtk_widget_add_css_class(l->list, "lyrics");
    setMargins(l->list, 120, 12, 240, 12);
    g_signal_connect(l->list, "row-activated", cb(+[](GtkListBox *, GtkListBoxRow *row, gpointer ud) {
        auto *l = static_cast<LyricsView *>(ud);
        const double sec = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(row), "ms")) / 1000.0;
        S().call("seek", J{{"seconds", sec}});
        S().seekLocal(sec);
        l->userUntil = 0;
        lyricsFollow(l, true);
    }), l);
    l->scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(l->scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(l->scroll), l->list);
    gtk_widget_set_vexpand(l->scroll, TRUE);
    GtkEventController *sc = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_VERTICAL);
    on(sc, "scroll-begin", [l] { l->userUntil = g_get_monotonic_time() + 4000000; });
    g_signal_connect(sc, "scroll", cb(+[](GtkEventControllerScroll *, double, double, gpointer ud) -> gboolean {
        static_cast<LyricsView *>(ud)->userUntil = g_get_monotonic_time() + 4000000;
        return FALSE;
    }), l);
    gtk_widget_add_controller(l->scroll, sc);
    l->plain = label("", {"lyrics-plain"});
    gtk_label_set_wrap(GTK_LABEL(l->plain), TRUE);
    gtk_label_set_selectable(GTK_LABEL(l->plain), TRUE);
    setMargins(l->plain, 24);
    GtkWidget *plainScroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(plainScroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(plainScroll), l->plain);
    l->stack = stateStack(l->scroll, statusPage("loom-lyrics-symbolic", "No lyrics for this track."));
    gtk_stack_add_named(GTK_STACK(l->stack), plainScroll, "plain");
    gtk_box_append(GTK_BOX(l->root), l->stack);
    l->source = label("", {"dim-label", "caption"}, 0.5f);
    setMargins(l->source, 6);
    gtk_box_append(GTK_BOX(l->root), l->source);
    S().onEvent(l->root, "lyrics", [l](JsonObject *) { lyricsRebuild(l); });
    S().onEvent(l->root, "tick", [l](JsonObject *) { lyricsFollow(l, false); });
    S().onEvent(l->root, "position", [l](JsonObject *) { lyricsFollow(l, true); });
    // Once shown and laid out, jump to the current line.
    on(l->root, "map", [l] {
        l->userUntil = 0;
        g_timeout_add_once(150, +[](gpointer ud) { lyricsFollow(static_cast<LyricsView *>(ud), true); }, l);
    });
    lyricsRebuild(l);
    return l->root;
}

// --- credits / text pages ------------------------------------------------------------------
GtkWidget *creditsPage()
{
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    GtkWidget *box = vbox(18);
    setMargins(box, 18);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), box);
    S().watchMany(box, {"nowPlayingInfo", "composerCredits"}, [box] {
        clearChildren(box);
        for (const auto &[lbl, people] : creditGroups()) {
            GtkWidget *g = vbox(4);
            gtk_box_append(GTK_BOX(g), label(lbl, {"dim-label", "caption-heading"}));
            if (GtkWidget *cl = creditLine(people, ""))
                gtk_widget_add_css_class(cl, "title-3"), gtk_box_append(GTK_BOX(g), cl);
            gtk_box_append(GTK_BOX(box), g);
        }
    });
    return sw;
}

struct TextPage {
    GtkWidget *root, *overline, *heading, *chips, *body, *source;
    std::vector<std::tuple<std::string, std::string, std::string>> texts;
    guint cur = 0;
};

void textPageShow(TextPage *t)
{
    if (t->texts.empty()) {
        linkLabelSet(t->body, "");
        gtk_label_set_text(GTK_LABEL(t->source), "");
        return;
    }
    const auto &[text, src, author] = t->texts[std::min<size_t>(t->cur, t->texts.size() - 1)];
    linkLabelSet(t->body, markdownToPango(text));
    gtk_label_set_text(GTK_LABEL(t->source), ("From " + src + (author.empty() ? "" : " · " + author)).c_str());
}

GtkWidget *textPage(const char *overline, std::initializer_list<const char *> props, std::function<std::pair<std::string, JsonArray *>()> data)
{
    auto *t = new TextPage;
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    t->root = vbox(12);
    setMargins(t->root, 18);
    g_object_set_data_full(G_OBJECT(t->root), "tp", t, +[](gpointer p) { delete static_cast<TextPage *>(p); });
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), t->root);
    t->overline = label(overline, {"accent", "caption-heading"});
    t->heading = label("", {"title-1"});
    gtk_label_set_wrap(GTK_LABEL(t->heading), TRUE);
    t->chips = adw_toggle_group_new();
    gtk_widget_set_halign(t->chips, GTK_ALIGN_START);
    t->body = linkLabel("", {"np-text"});
    gtk_label_set_max_width_chars(GTK_LABEL(t->body), 1);
    t->source = label("", {"dim-label", "caption"});
    for (GtkWidget *w : {t->overline, t->heading, t->chips, t->body, t->source})
        gtk_box_append(GTK_BOX(t->root), w);
    on(t->chips, "notify::active", [t] {
        t->cur = adw_toggle_group_get_active(ADW_TOGGLE_GROUP(t->chips));
        textPageShow(t);
    });
    S().watchMany(t->root, props, [t, data] {
        auto [heading, arr] = data();
        gtk_label_set_text(GTK_LABEL(t->heading), heading.c_str());
        t->texts.clear();
        for (guint i = 0; i < jlen(arr); ++i) {
            JsonObject *o = jat(arr, i);
            if (!jstr(o, "text").empty())
                t->texts.emplace_back(jstr(o, "text"), jstr(o, "source").empty() ? "Roon" : jstr(o, "source"), jstr(o, "author"));
        }
        adw_toggle_group_remove_all(ADW_TOGGLE_GROUP(t->chips));
        for (const auto &tx : t->texts) {
            AdwToggle *tg = adw_toggle_new();
            adw_toggle_set_label(tg, std::get<1>(tx).c_str());
            adw_toggle_group_add(ADW_TOGGLE_GROUP(t->chips), tg);
        }
        gtk_widget_set_visible(t->chips, t->texts.size() > 1);
        t->cur = 0;
        textPageShow(t);
    });
    return sw;
}

} // namespace

// ============================================================================================
// TallBin: one child, natural height as tall as the window allows. AdwBottomSheet sizes the sheet
// by its natural height, and the breakpoint bin inside reports only its minimum.
// ============================================================================================
struct _LoomTallBin {
    GtkWidget parent;
};
G_DECLARE_FINAL_TYPE(LoomTallBin, loom_tall_bin, LOOM, TALL_BIN, GtkWidget)
G_DEFINE_FINAL_TYPE(LoomTallBin, loom_tall_bin, GTK_TYPE_WIDGET)

static void loom_tall_bin_measure(GtkWidget *w, GtkOrientation o, int for_size, int *min, int *nat, int *minb, int *natb)
{
    *min = *nat = 0;
    *minb = *natb = -1;
    if (GtkWidget *child = gtk_widget_get_first_child(w)) {
        gtk_widget_measure(child, o, for_size, min, nat, nullptr, nullptr);
        if (o == GTK_ORIENTATION_VERTICAL)
            *nat = std::max(*nat, 4000);
    }
}
static void loom_tall_bin_allocate(GtkWidget *w, int width, int height, int baseline)
{
    if (GtkWidget *child = gtk_widget_get_first_child(w))
        gtk_widget_allocate(child, width, height, baseline, nullptr);
}
static void loom_tall_bin_dispose(GObject *o)
{
    while (GtkWidget *child = gtk_widget_get_first_child(GTK_WIDGET(o)))
        gtk_widget_unparent(child);
    G_OBJECT_CLASS(loom_tall_bin_parent_class)->dispose(o);
}
static void loom_tall_bin_class_init(LoomTallBinClass *klass)
{
    GTK_WIDGET_CLASS(klass)->measure = loom_tall_bin_measure;
    GTK_WIDGET_CLASS(klass)->size_allocate = loom_tall_bin_allocate;
    G_OBJECT_CLASS(klass)->dispose = loom_tall_bin_dispose;
}
static void loom_tall_bin_init(LoomTallBin *) {}

// ============================================================================================
// Player
// ============================================================================================
Player::Player(App &a)
    : m_app(a)
{
    Store &s = a.store;

    // --- mini player (bottom bar) ---
    m_bar = gtk_overlay_new();
    gtk_widget_add_css_class(m_bar, "mini-player");
    GtkWidget *row = hbox(12);
    setMargins(row, 8, 12, 8, 12);
    gtk_overlay_set_child(GTK_OVERLAY(m_bar), row);
    GtkWidget *art = cover("", 48, CoverShape::Square, "audio-x-generic-symbolic");
    gtk_widget_set_valign(art, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(row), art);
    GtkWidget *meta = vbox(0);
    gtk_widget_set_hexpand(meta, TRUE);
    gtk_widget_set_valign(meta, GTK_ALIGN_CENTER);
    GtkWidget *title = linkLabel("", {"heading", "mini-title"});
    gtk_label_set_wrap(GTK_LABEL(title), FALSE);
    gtk_label_set_ellipsize(GTK_LABEL(title), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(title), 1);
    GtkWidget *artists = linkLabel("", {"dim-label", "credit-line"});
    gtk_label_set_wrap(GTK_LABEL(artists), FALSE);
    gtk_label_set_ellipsize(GTK_LABEL(artists), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(artists), 1);
    gtk_box_append(GTK_BOX(meta), title);
    gtk_box_append(GTK_BOX(meta), artists);
    gtk_box_append(GTK_BOX(row), meta);
    m_wideOnly = hbox(6);
    m_zoneBtn = zoneButton(true);
    m_volBtn = volumeButton(false);
    gtk_box_append(GTK_BOX(m_wideOnly), m_zoneBtn);
    gtk_box_append(GTK_BOX(m_wideOnly), m_volBtn);
    gtk_widget_add_css_class(m_wideOnly, "mini-tools");
    gtk_box_append(GTK_BOX(row), m_wideOnly);
    GtkWidget *prev = transportButton("media-skip-backward-symbolic", "Previous", [] { S().call("previous"); });
    GtkWidget *play = iconButton("media-playback-start-symbolic", "Play", {"circular", "play-button"});
    onClick(play, [] { S().call("playpause"); });
    GtkWidget *next = transportButton("media-skip-forward-symbolic", "Next", [] { S().call("next"); });
    gtk_box_append(GTK_BOX(row), prev);
    gtk_box_append(GTK_BOX(row), play);
    gtk_box_append(GTK_BOX(row), next);
    GtkWidget *progress = gtk_progress_bar_new();
    gtk_widget_add_css_class(progress, "mini-progress");
    gtk_widget_set_valign(progress, GTK_ALIGN_START);
    gtk_widget_set_can_target(progress, FALSE);
    gtk_overlay_add_overlay(GTK_OVERLAY(m_bar), progress);

    auto updateBar = [art, title, artists, play, prev, next] {
        Store &s = S();
        JsonObject *np = s.nowPlaying();
        JsonObject *info = s.propObj("nowPlayingInfo");
        const std::string t = jstr(np, "title");
        const std::string link = s.propStr("publicLink");
        if (t.empty()) {
            const char *msg = link == "pairing" ? "Enable Loom in Roon" : link == "connected" ? "Nothing playing" : "Connecting to Roon…";
            linkLabelSet(title, esc(msg));
            linkLabelSet(artists, link == "pairing" ? esc("Settings › Extensions › Loom › Enable") : std::string());
        } else {
            linkLabelSet(title, titleMarkup(t, jstr(info, "albumKey")));
            JsonArray *perf = jarr(info, "performedBy");
            if (jlen(perf))
                linkLabelSet(artists, peopleMarkup(perf));
            else
                linkLabelSet(artists, esc(jstr(np, "artist")));
        }
        gtk_widget_set_visible(artists, !std::string(gtk_label_get_text(GTK_LABEL(artists))).empty());
        coverSetKey(art, jstr(np, "image"));
        JsonObject *z = s.currentZone();
        const bool playing = jstr(z, "state") == "playing";
        gtk_button_set_icon_name(GTK_BUTTON(play), playing ? "media-playback-pause-symbolic" : "media-playback-start-symbolic");
        gtk_widget_set_tooltip_text(play, playing ? "Pause (Space)" : "Play (Space)");
        gtk_widget_set_sensitive(play, z != nullptr);
        gtk_widget_set_sensitive(prev, jbool(z, "canPrevious", true));
        gtk_widget_set_sensitive(next, jbool(z, "canNext", true));
    };
    s.watchMany(m_bar, {"nowPlaying", "nowPlayingInfo", "publicLink", "currentZone"}, updateBar);
    auto updateProgress = [progress] {
        const double len = jnum(S().nowPlaying(), "length");
        gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(progress), len > 0 ? std::clamp(S().position() / len, 0.0, 1.0) : 0.0);
    };
    s.onEvent(m_bar, "tick", [updateProgress](JsonObject *) { updateProgress(); });
    s.onEvent(m_bar, "position", [updateProgress](JsonObject *) { updateProgress(); });
    s.watch(m_bar, "nowPlaying", updateProgress);

    // --- Now Playing (the sheet) ---
    GtkWidget *backdropOv = gtk_overlay_new();
    gtk_widget_add_css_class(backdropOv, "now-playing");
    GtkWidget *backdrop = gtk_picture_new();
    gtk_picture_set_content_fit(GTK_PICTURE(backdrop), GTK_CONTENT_FIT_COVER);
    gtk_picture_set_can_shrink(GTK_PICTURE(backdrop), TRUE);
    gtk_widget_add_css_class(backdrop, "np-backdrop");
    gtk_widget_set_can_target(backdrop, FALSE);
    gtk_overlay_set_child(GTK_OVERLAY(backdropOv), backdrop);

    GtkWidget *bin = adw_breakpoint_bin_new();
    gtk_widget_set_size_request(bin, 360, 360);
    gtk_overlay_add_overlay(GTK_OVERLAY(backdropOv), bin);
    m_sheet = GTK_WIDGET(g_object_new(loom_tall_bin_get_type(), nullptr));
    gtk_widget_set_parent(backdropOv, m_sheet);
    gtk_widget_set_overflow(m_sheet, GTK_OVERFLOW_HIDDEN);

    GtkWidget *tv = adw_toolbar_view_new();
    adw_breakpoint_bin_set_child(ADW_BREAKPOINT_BIN(bin), tv);
    GtkWidget *hdr = adw_header_bar_new();
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
    adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
    gtk_widget_add_css_class(hdr, "flat");
    GtkWidget *close = iconButton("pan-down-symbolic", "Close (Ctrl+S)", {"flat"});
    onClick(close, [] { app().closeNowPlaying(); });
    adw_header_bar_pack_start(ADW_HEADER_BAR(hdr), close);
    m_detailsToggle = gtk_toggle_button_new();
    gtk_button_set_icon_name(GTK_BUTTON(m_detailsToggle), "view-list-symbolic");
    gtk_widget_set_tooltip_text(m_detailsToggle, "Queue and more");
    gtk_widget_add_css_class(m_detailsToggle, "flat");
    gtk_widget_set_visible(m_detailsToggle, FALSE);
    adw_header_bar_pack_end(ADW_HEADER_BAR(hdr), m_detailsToggle);
    GtkWidget *customize = iconButton("preferences-other-symbolic", "Customize Now Playing", {"flat"});
    onClick(customize, [] { openNpCustomize(); });
    adw_header_bar_pack_end(ADW_HEADER_BAR(hdr), customize);
    GtkWidget *hdrTitle = adw_window_title_new("Now Playing", "");
    adw_header_bar_set_title_widget(ADW_HEADER_BAR(hdr), hdrTitle);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hdr);
    s.watch(hdrTitle, "currentZone", [hdrTitle] { adw_window_title_set_subtitle(ADW_WINDOW_TITLE(hdrTitle), jstr(S().currentZone(), "name").c_str()); });

    // player column
    GtkWidget *pcol = vbox(12);
    gtk_widget_add_css_class(pcol, "np-player");
    gtk_widget_set_valign(pcol, GTK_ALIGN_CENTER);
    setMargins(pcol, 6, 24, 18, 24);
    GtkWidget *clamp = adw_clamp_new();
    adw_clamp_set_maximum_size(ADW_CLAMP(clamp), 440);
    GtkWidget *frame = gtk_aspect_frame_new(0.5f, 0.5f, 1.0f, FALSE);
    GtkWidget *npCover = cover("", -1, CoverShape::Square, "audio-x-generic-symbolic", "large");
    gtk_widget_set_size_request(npCover, 160, 160);
    gtk_aspect_frame_set_child(GTK_ASPECT_FRAME(frame), npCover);
    adw_clamp_set_child(ADW_CLAMP(clamp), frame);
    gtk_widget_set_vexpand(clamp, TRUE);
    gtk_box_append(GTK_BOX(pcol), clamp);
    GtkWidget *info = vbox(4);
    GtkWidget *tRow = hbox(6);
    GtkWidget *npTitle = linkLabel("", {"title-2", "np-title"}, 0.5f);
    gtk_label_set_justify(GTK_LABEL(npTitle), GTK_JUSTIFY_CENTER);
    gtk_label_set_max_width_chars(GTK_LABEL(npTitle), 1);
    gtk_label_set_lines(GTK_LABEL(npTitle), 3);
    gtk_label_set_ellipsize(GTK_LABEL(npTitle), PANGO_ELLIPSIZE_END);
    gtk_widget_set_hexpand(npTitle, TRUE);
    GtkWidget *heart = heartButton(false, [](bool on) {
        const std::string oid = jstr(S().propObj("nowPlayingInfo"), "oid");
        if (!oid.empty())
            S().call("trackAction", J{{"oid", oid}, {"action", on ? "favorite" : "unfavorite"}});
    });
    GtkWidget *npMore = iconButton("view-more-symbolic", "More", {"flat", "circular"});
    onClick(npMore, [npMore] {
        JsonObject *info = S().propObj("nowPlayingInfo");
        JsonObject *np = S().nowPlaying();
        openItemMenu(npMore, "track", jstr(info, "oid"), J{{"title", jstr(np, "title")}, {"subtitle", jstr(np, "artist")}, {"image", jstr(np, "image")}});
    });
    // Title centred between the heart and ⋯ (Nocturne / Amberol style).
    gtk_box_append(GTK_BOX(tRow), heart);
    gtk_box_append(GTK_BOX(tRow), npTitle);
    gtk_box_append(GTK_BOX(tRow), npMore);
    gtk_box_append(GTK_BOX(info), tRow);
    GtkWidget *onAlbum = linkLabel("", {"np-album"}, 0.5f);
    gtk_label_set_justify(GTK_LABEL(onAlbum), GTK_JUSTIFY_CENTER);
    gtk_label_set_max_width_chars(GTK_LABEL(onAlbum), 1);
    gtk_box_append(GTK_BOX(info), onAlbum);
    GtkWidget *credits = vbox(2);
    gtk_box_append(GTK_BOX(info), credits);
    GtkWidget *fmt = label("", {"format-chip"});
    gtk_widget_set_halign(fmt, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_top(fmt, 4);
    gtk_box_append(GTK_BOX(info), fmt);
    gtk_box_append(GTK_BOX(pcol), info);
    gtk_box_append(GTK_BOX(pcol), seekBar());

    GtkWidget *transport = hbox(12);
    gtk_widget_set_halign(transport, GTK_ALIGN_CENTER);
    GtkWidget *shuffle = gtk_toggle_button_new();
    gtk_button_set_icon_name(GTK_BUTTON(shuffle), "media-playlist-shuffle-symbolic");
    addClasses(shuffle, {"flat", "circular"});
    gtk_widget_set_valign(shuffle, GTK_ALIGN_CENTER);
    gtk_widget_set_tooltip_text(shuffle, "Shuffle");
    GtkWidget *bigPrev = transportButton("media-skip-backward-symbolic", "Previous (Ctrl+J)", [] { S().call("previous"); });
    GtkWidget *bigPlay = iconButton("media-playback-start-symbolic", "Play", {"circular", "suggested-action", "np-play"});
    onClick(bigPlay, [] { S().call("playpause"); });
    GtkWidget *bigNext = transportButton("media-skip-forward-symbolic", "Next (Ctrl+K)", [] { S().call("next"); });
    GtkWidget *loop = gtk_toggle_button_new();
    gtk_button_set_icon_name(GTK_BUTTON(loop), "media-playlist-repeat-symbolic");
    addClasses(loop, {"flat", "circular"});
    gtk_widget_set_valign(loop, GTK_ALIGN_CENTER);
    for (GtkWidget *w : {shuffle, bigPrev, bigPlay, bigNext, loop})
        gtk_box_append(GTK_BOX(transport), w);
    gtk_box_append(GTK_BOX(pcol), transport);
    g_signal_connect(loop, "clicked", cb(+[](GtkButton *b, gpointer) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(b), !gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(b)));
        S().call("loop", J{{"mode", loopNext(jstr(S().currentZone(), "loop"))}});
    }), nullptr);
    g_signal_connect(shuffle, "clicked", cb(+[](GtkButton *b, gpointer) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(b), !gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(b)));
        S().call("shuffle", J{{"on", !jbool(S().currentZone(), "shuffle")}});
    }), nullptr);
    GtkWidget *tools = hbox(6);
    gtk_widget_set_halign(tools, GTK_ALIGN_CENTER);
    GtkWidget *radio = gtk_toggle_button_new();
    gtk_button_set_icon_name(GTK_BUTTON(radio), "loom-radio-symbolic");
    addClasses(radio, {"flat", "circular"});
    gtk_widget_set_valign(radio, GTK_ALIGN_CENTER);
    gtk_widget_set_tooltip_text(radio, "Roon Radio");
    g_signal_connect(radio, "clicked", cb(+[](GtkButton *b, gpointer) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(b), !gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(b)));
        S().call("radio", J{{"on", !jbool(S().currentZone(), "radio")}});
    }), nullptr);
    gtk_box_append(GTK_BOX(tools), radio);
    gtk_box_append(GTK_BOX(tools), zoneButton(true));
    gtk_box_append(GTK_BOX(tools), volumeButton(true));
    gtk_box_append(GTK_BOX(pcol), tools);

    auto updateNp = [npCover, npTitle, heart, npMore, onAlbum, credits, fmt, backdrop] {
        Store &s = S();
        JsonObject *np = s.nowPlaying();
        JsonObject *info = s.propObj("nowPlayingInfo");
        const std::string t = jstr(np, "title");
        coverSetKey(npCover, jstr(np, "image"));
        linkLabelSet(npTitle, t.empty() ? esc("Nothing playing") : titleMarkup(t, jstr(info, "albumKey")));
        heartSet(heart, jbool(info, "favorite"));
        gtk_widget_set_visible(heart, !jstr(info, "oid").empty() && !t.empty());
        gtk_widget_set_visible(npMore, !jstr(info, "oid").empty() && !t.empty());
        const std::string albumTitle = jstr(info, "albumTitle").empty() ? jstr(np, "album") : jstr(info, "albumTitle");
        if (!albumTitle.empty() && !t.empty()) {
            const std::string key = jstr(info, "albumKey");
            linkLabelSet(onAlbum, "On " + (key.empty() ? esc(albumTitle) : "<a href=\"" + esc(href("album", key)) + "\">" + esc(albumTitle) + "</a>"));
        } else {
            linkLabelSet(onAlbum, "");
        }
        gtk_widget_set_visible(onAlbum, !albumTitle.empty() && !t.empty());
        clearChildren(credits);
        if (!t.empty()) {
            auto groups = creditGroups();
            for (const auto &[lbl, people] : groups)
                if (GtkWidget *cl = creditLine(people, lbl)) {
                    gtk_label_set_xalign(GTK_LABEL(cl), 0.5f);
                    gtk_label_set_justify(GTK_LABEL(cl), GTK_JUSTIFY_CENTER);
                    gtk_label_set_lines(GTK_LABEL(cl), 3);
                    gtk_label_set_ellipsize(GTK_LABEL(cl), PANGO_ELLIPSIZE_END);
                    gtk_box_append(GTK_BOX(credits), cl);
                }
            if (groups.empty() && !jstr(np, "artist").empty())
                gtk_box_append(GTK_BOX(credits), label(jstr(np, "artist"), {"dim-label"}, 0.5f));
        }
        const std::string f = jstr(info, "format").empty() ? jstr(np, "format") : jstr(info, "format");
        gtk_label_set_text(GTK_LABEL(fmt), f.c_str());
        gtk_widget_set_visible(fmt, !f.empty() && !t.empty() && s.propBool("nowPlayingFormat", true));
        // Backdrop: the cover, or the artist's photo when Now playing's background is "Artist".
        std::string bg = jstr(np, "image");
        JsonArray *pages = s.propArr("nowPlayingPages");
        for (guint i = 0; i < jlen(pages); ++i)
            if (jstr(jat(pages, i), "type") == "Nowplaying" && jstr(jat(pages, i), "bg") == "Artist") {
                JsonObject *ar = s.propObj("nowPlayingArtist");
                const std::string photo = jstr(ar, "banner").empty() ? jstr(ar, "image") : jstr(ar, "banner");
                if (!photo.empty())
                    bg = photo;
            }
        if (bg.empty())
            gtk_picture_set_paintable(GTK_PICTURE(backdrop), nullptr);
        else
            app().art.loadInto(GTK_PICTURE(backdrop), bg, 400);
    };
    s.watchMany(pcol, {"nowPlaying", "nowPlayingInfo", "composerCredits", "nowPlayingFormat", "nowPlayingPages", "nowPlayingArtist"}, updateNp);
    s.watch(pcol, "currentZone", [bigPlay, loop, shuffle, radio, bigPrev, bigNext] {
        JsonObject *z = S().currentZone();
        const bool playing = jstr(z, "state") == "playing";
        gtk_button_set_icon_name(GTK_BUTTON(bigPlay), playing ? "media-playback-pause-symbolic" : "media-playback-start-symbolic");
        gtk_widget_set_tooltip_text(bigPlay, playing ? "Pause (Space)" : "Play (Space)");
        const std::string lp = jstr(z, "loop");
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(loop), !lp.empty() && lp != "disabled");
        gtk_button_set_icon_name(GTK_BUTTON(loop), lp == "loop_one" ? "media-playlist-repeat-song-symbolic" : "media-playlist-repeat-symbolic");
        gtk_widget_set_tooltip_text(loop, lp == "loop_one" ? "Loop one" : lp == "loop" ? "Loop" : "Loop off");
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(shuffle), jbool(z, "shuffle"));
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(radio), jbool(z, "radio"));
        gtk_widget_set_sensitive(bigPrev, jbool(z, "canPrevious", true));
        gtk_widget_set_sensitive(bigNext, jbool(z, "canNext", true));
    });

    // details: Queue / Lyrics / Credits / Composition / Review / Artist bio
    GtkWidget *dcol = vbox(6);
    gtk_widget_add_css_class(dcol, "np-details");
    setMargins(dcol, 6, 18, 12, 6);
    m_details = adw_view_stack_new();
    adw_view_stack_set_vhomogeneous(ADW_VIEW_STACK(m_details), FALSE);
    gtk_widget_set_vexpand(m_details, TRUE);
    GtkWidget *switcher = adw_inline_view_switcher_new();
    adw_inline_view_switcher_set_stack(ADW_INLINE_VIEW_SWITCHER(switcher), ADW_VIEW_STACK(m_details));
    adw_inline_view_switcher_set_can_shrink(ADW_INLINE_VIEW_SWITCHER(switcher), TRUE);
    gtk_widget_add_css_class(switcher, "flat");
    gtk_widget_set_halign(switcher, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(dcol), switcher);
    gtk_box_append(GTK_BOX(dcol), m_details);

    struct PageSpec {
        const char *name, *title, *icon, *type;
        GtkWidget *w;
    };
    auto *specs = new std::vector<PageSpec>{
        {"queue", "Queue", "view-list-symbolic", "", queuePage()},
        {"lyrics", "Lyrics", "loom-lyrics-symbolic", "Lyrics", lyricsPage()},
        {"credits", "Credits", "system-users-symbolic", "Credits", creditsPage()},
        {"composition", "Composition", "audio-x-generic-symbolic", "Composition",
         textPage("Composition", {"nowPlayingInfo", "nowPlaying"}, [] {
             JsonObject *c = jobj(S().propObj("nowPlayingInfo"), "composition");
             return std::make_pair(jstr(c, "title").empty() ? jstr(S().nowPlaying(), "title") : jstr(c, "title"), jarr(c, "texts"));
         })},
        {"review", "Review", "document-edit-symbolic", "Review",
         textPage("Album review", {"nowPlayingInfo", "nowPlaying"}, [] {
             JsonObject *i = S().propObj("nowPlayingInfo");
             return std::make_pair(jstr(i, "albumTitle").empty() ? jstr(S().nowPlaying(), "album") : jstr(i, "albumTitle"), jarr(i, "review"));
         })},
        {"bio", "Artist bio", "avatar-default-symbolic", "Bio",
         textPage("Artist bio", {"nowPlayingArtist"}, [] {
             JsonObject *a = S().propObj("nowPlayingArtist");
             return std::make_pair(jstr(a, "name"), jarr(a, "bioSources"));
         })},
    };
    g_object_set_data_full(G_OBJECT(m_details), "specs", specs, +[](gpointer p) { delete static_cast<std::vector<PageSpec> *>(p); });
    for (auto &sp : *specs) {
        g_object_ref_sink(sp.w);
        AdwViewStackPage *pg = adw_view_stack_add_titled_with_icon(ADW_VIEW_STACK(m_details), sp.w, sp.name, sp.title, sp.icon);
        (void)pg;
    }
    // Which pages show, in her nowPlayingPages order (Queue first); pages with nothing to show hide.
    GtkWidget *details = m_details;
    auto updatePages = [details, specs] {
        Store &s = S();
        JsonArray *list = s.propArr("nowPlayingPages");
        std::vector<std::string> order;
        std::set<std::string> checked;
        for (guint i = 0; i < jlen(list); ++i) {
            JsonObject *p = jat(list, i);
            order.push_back(jstr(p, "type"));
            if (jbool(p, "checked", true))
                checked.insert(jstr(p, "type"));
        }
        if (order.empty()) {
            order = {"Nowplaying", "Lyrics", "Composition", "Review", "Bio", "Credits"};
            checked = {order.begin(), order.end()};
        }
        JsonObject *info = s.propObj("nowPlayingInfo");
        auto hasData = [&](const std::string &type) {
            if (type == "Lyrics")
                return !s.lyricsLrc().empty() || !s.lyricsPlain().empty();
            if (type == "Composition")
                return jlen(jarr(jobj(info, "composition"), "texts")) > 0;
            if (type == "Review")
                return jlen(jarr(info, "review")) > 0;
            if (type == "Bio")
                return jlen(jarr(s.propObj("nowPlayingArtist"), "bioSources")) > 0;
            if (type == "Credits")
                return !creditGroups().empty();
            return true;
        };
        const char *visible = adw_view_stack_get_visible_child_name(ADW_VIEW_STACK(details));
        const std::string keep = visible ? visible : "queue";
        std::vector<PageSpec *> ordered{&(*specs)[0]};
        for (const auto &type : order)
            for (auto &sp : *specs)
                if (type == sp.type)
                    ordered.push_back(&sp);
        for (auto &sp : *specs)
            if (std::find(ordered.begin(), ordered.end(), &sp) == ordered.end())
                ordered.push_back(&sp);
        // Re-add in order (AdwViewStack keeps insertion order).
        std::vector<std::string> cur;
        GListModel *pagesModel = G_LIST_MODEL(adw_view_stack_get_pages(ADW_VIEW_STACK(details)));
        for (guint i = 0; i < g_list_model_get_n_items(pagesModel); ++i) {
            auto *pg = ADW_VIEW_STACK_PAGE(g_list_model_get_item(pagesModel, i));
            cur.push_back(adw_view_stack_page_get_name(pg));
            g_object_unref(pg);
        }
        g_object_unref(pagesModel);
        std::vector<std::string> want;
        for (auto *sp : ordered)
            want.push_back(sp->name);
        if (cur != want) {
            for (auto &sp : *specs)
                adw_view_stack_remove(ADW_VIEW_STACK(details), sp.w);
            for (auto *sp : ordered)
                adw_view_stack_add_titled_with_icon(ADW_VIEW_STACK(details), sp->w, sp->name, sp->title, sp->icon);
        }
        for (auto *sp : ordered) {
            const bool show = std::string(sp->name) == "queue" || (checked.count(sp->type) && hasData(sp->type));
            adw_view_stack_page_set_visible(adw_view_stack_get_page(ADW_VIEW_STACK(details), sp->w), show);
        }
        if (adw_view_stack_get_child_by_name(ADW_VIEW_STACK(details), keep.c_str()) &&
            adw_view_stack_page_get_visible(adw_view_stack_get_page(ADW_VIEW_STACK(details), adw_view_stack_get_child_by_name(ADW_VIEW_STACK(details), keep.c_str()))))
            adw_view_stack_set_visible_child_name(ADW_VIEW_STACK(details), keep.c_str());
        else
            adw_view_stack_set_visible_child_name(ADW_VIEW_STACK(details), "queue");
    };
    s.watchMany(m_details, {"nowPlayingPages", "nowPlayingInfo", "nowPlayingArtist", "composerCredits"}, updatePages);
    s.onEvent(m_details, "lyrics", [updatePages](JsonObject *) { updatePages(); });

    // layouts: wide = player | details, narrow = one of them (header toggle)
    GtkWidget *mlv = adw_multi_layout_view_new();
    GtkWidget *wideBox = hbox(0);
    GtkWidget *slotP = adw_layout_slot_new("player");
    gtk_widget_set_size_request(slotP, 380, -1);
    gtk_widget_set_hexpand(slotP, TRUE);
    GtkWidget *slotD = adw_layout_slot_new("details");
    gtk_widget_set_hexpand(slotD, TRUE);
    gtk_box_append(GTK_BOX(wideBox), slotP);
    gtk_box_append(GTK_BOX(wideBox), slotD);
    gtk_box_set_homogeneous(GTK_BOX(wideBox), TRUE);
    AdwLayout *wide = adw_layout_new(wideBox);
    adw_layout_set_name(wide, "wide");
    adw_multi_layout_view_add_layout(ADW_MULTI_LAYOUT_VIEW(mlv), wide);
    m_modes = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(m_modes), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    gtk_stack_add_named(GTK_STACK(m_modes), adw_layout_slot_new("player"), "player");
    gtk_stack_add_named(GTK_STACK(m_modes), adw_layout_slot_new("details"), "details");
    AdwLayout *narrow = adw_layout_new(m_modes);
    adw_layout_set_name(narrow, "narrow");
    adw_multi_layout_view_add_layout(ADW_MULTI_LAYOUT_VIEW(mlv), narrow);
    GtkWidget *pscroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(pscroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(pscroll), TRUE);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(pscroll), pcol);
    adw_multi_layout_view_set_child(ADW_MULTI_LAYOUT_VIEW(mlv), "player", pscroll);
    adw_multi_layout_view_set_child(ADW_MULTI_LAYOUT_VIEW(mlv), "details", dcol);
    adw_multi_layout_view_set_layout_name(ADW_MULTI_LAYOUT_VIEW(mlv), "wide");
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), mlv);

    AdwBreakpoint *bp = adw_breakpoint_new(adw_breakpoint_condition_parse("max-width: 760sp"));
    GValue nv = G_VALUE_INIT;
    g_value_init(&nv, G_TYPE_STRING);
    g_value_set_string(&nv, "narrow");
    adw_breakpoint_add_setter(bp, G_OBJECT(mlv), "layout-name", &nv);
    g_value_unset(&nv);
    GValue tvv = G_VALUE_INIT;
    g_value_init(&tvv, G_TYPE_BOOLEAN);
    g_value_set_boolean(&tvv, TRUE);
    adw_breakpoint_add_setter(bp, G_OBJECT(m_detailsToggle), "visible", &tvv);
    g_value_unset(&tvv);
    adw_breakpoint_bin_add_breakpoint(ADW_BREAKPOINT_BIN(bin), bp);
    GtkWidget *modes = m_modes;
    on(m_detailsToggle, "toggled", [this, modes] {
        gtk_stack_set_visible_child_name(GTK_STACK(modes), gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(m_detailsToggle)) ? "details" : "player");
    });
}

void Player::select(const std::string &page)
{
    if (page == "nowplaying" || page.empty()) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(m_detailsToggle), FALSE);
        return;
    }
    if (adw_view_stack_get_child_by_name(ADW_VIEW_STACK(m_details), page.c_str()))
        adw_view_stack_set_visible_child_name(ADW_VIEW_STACK(m_details), page.c_str());
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(m_detailsToggle), TRUE);
}

void Player::sheetOpened(bool open)
{
    if (open == m_open)
        return;
    m_open = open;
    m_app.store.call("nowPlayingDetails", J{{"on", open}});
}

void Player::nudgeVolume(int dir)
{
    JsonObject *o = m_app.store.currentOutput();
    if (!o || !jbool(o, "hasVolume"))
        return;
    const double v = std::clamp(jnum(o, "volume") + dir * 2.0, jnum(o, "min"), jnum(o, "max", 100));
    m_app.store.call("volume", J{{"output", jstr(o, "id")}, {"value", int(std::lround(v))}});
}

void Player::popupZones() { gtk_menu_button_popup(GTK_MENU_BUTTON(m_zoneBtn)); }
void Player::popupVolume() { gtk_menu_button_popup(GTK_MENU_BUTTON(m_volBtn)); }

void Player::toggleMute()
{
    if (JsonObject *o = m_app.store.currentOutput())
        m_app.store.call("mute", J{{"output", jstr(o, "id")}});
}


// ============================================================================================
// Now Playing "Customize" (DMS NpCustomizeDialog): Roon's nowplaying_pages_v2 list in order, each
// with a switch, the Now playing page's background, and "Show track format".
// ============================================================================================
namespace {
struct NpPage {
    std::string type, bg;   // bg "" = null
    bool checked = true;
};

const char *npPageName(const std::string &type)
{
    static const struct {
        const char *type, *name;
    } names[] = {{"Nowplaying", "Now playing"}, {"Lyrics", "Lyrics"}, {"Composition", "Composition description"},
                 {"Review", "Album review"}, {"Bio", "Artist bio"}, {"Credits", "Track credits"}};
    for (const auto &n : names)
        if (type == n.type)
            return n.name;
    return nullptr;   // "Clean" stays in the list so the order round-trips, but is not offered
}

std::vector<NpPage> npPages()
{
    std::vector<NpPage> out;
    JsonArray *arr = S().propArr("nowPlayingPages");
    for (guint i = 0; i < jlen(arr); ++i) {
        JsonObject *p = jat(arr, i);
        out.push_back({jstr(p, "type"), jstr(p, "bg"), jbool(p, "checked", true)});
    }
    if (out.empty())
        out = {{"Nowplaying", "Album", true}, {"Lyrics", "", true}, {"Composition", "", true}, {"Review", "", true}, {"Bio", "", true}, {"Credits", "", true}};
    return out;
}

void npSave(const std::vector<NpPage> &list)
{
    std::vector<Jv> out;
    for (const NpPage &p : list) {
        J j{{"type", p.type}, {"checked", p.checked}};
        j.set("bg", p.bg.empty() ? Jv(json_node_new(JSON_NODE_NULL)) : Jv(p.bg));
        out.push_back(Jv(j));
    }
    S().setSetting("nowPlayingPages", Jv::array(out));
}
} // namespace

void openNpCustomize()
{
    AdwDialog *dlg = adw_dialog_new();
    adw_dialog_set_title(dlg, "Customize");
    adw_dialog_set_content_width(dlg, 460);
    adw_dialog_set_content_height(dlg, 660);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    GtkWidget *page = adw_preferences_page_new();
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
    adw_dialog_set_child(dlg, tv);

    GtkWidget *pages = sui::group(page, nullptr, "Pages to show, in this order.");
    auto rows = std::make_shared<std::vector<GtkWidget *>>();
    S().watch(pages, "nowPlayingPages", [pages, rows] {
        sui::keepScroll(pages, [&] {
            for (GtkWidget *r : *rows)
                adw_preferences_group_remove(ADW_PREFERENCES_GROUP(pages), r);
            rows->clear();
            const std::vector<NpPage> list = npPages();
            std::vector<size_t> vis;   // list indices that are offered
            for (size_t i = 0; i < list.size(); ++i)
                if (npPageName(list[i].type))
                    vis.push_back(i);
            for (size_t v = 0; v < vis.size(); ++v) {
                const NpPage &p = list[vis[v]];
                GtkWidget *row = adw_switch_row_new();
                adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), npPageName(p.type));
                adw_switch_row_set_active(ADW_SWITCH_ROW(row), p.checked);
                const std::string type = p.type;
                on(row, "notify::active", [row, type] {
                    std::vector<NpPage> l = npPages();
                    for (NpPage &q : l)
                        if (q.type == type && q.checked != bool(adw_switch_row_get_active(ADW_SWITCH_ROW(row))))
                            q.checked = adw_switch_row_get_active(ADW_SWITCH_ROW(row));
                    npSave(l);
                });
                GtkWidget *handle = sui::dragHandle();
                adw_action_row_add_prefix(ADW_ACTION_ROW(row), handle);
                auto move = [](const std::vector<size_t> &visible, int from, int to) {
                    if (from < 0 || to < 0 || size_t(from) >= visible.size() || size_t(to) >= visible.size())
                        return;
                    std::vector<NpPage> l = npPages();
                    NpPage it = l[visible[size_t(from)]];
                    const size_t dest = visible[size_t(to)];
                    l.erase(l.begin() + long(visible[size_t(from)]));
                    l.insert(l.begin() + long(dest), it);
                    npSave(l);
                };
                sui::makeReorderable(row, handle, int(v), [vis, move](int from, int to) { move(vis, from, to); });
                for (int dir : {-1, 1}) {
                    GtkWidget *b = iconButton(dir < 0 ? "go-up-symbolic" : "go-down-symbolic", dir < 0 ? "Move up" : "Move down", {"flat", "circular"});
                    gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
                    gtk_widget_set_sensitive(b, dir < 0 ? v > 0 : v + 1 < vis.size());
                    onClick(b, [vis, move, v, dir] { move(vis, int(v), int(v) + dir); });
                    adw_action_row_add_suffix(ADW_ACTION_ROW(row), b);
                }
                adw_preferences_group_add(ADW_PREFERENCES_GROUP(pages), row);
                rows->push_back(row);
                if (p.type == "Nowplaying" && p.checked) {
                    GtkWidget *bg = adw_combo_row_new();
                    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(bg), "Background");
                    GtkStringList *sl = gtk_string_list_new(nullptr);
                    gtk_string_list_append(sl, "Album art");
                    gtk_string_list_append(sl, "Artist photo");
                    adw_combo_row_set_model(ADW_COMBO_ROW(bg), G_LIST_MODEL(sl));
                    g_object_unref(sl);
                    adw_combo_row_set_selected(ADW_COMBO_ROW(bg), p.bg == "Artist" ? 1 : 0);
                    on(bg, "notify::selected", [bg] {
                        std::vector<NpPage> l = npPages();
                        const std::string want = adw_combo_row_get_selected(ADW_COMBO_ROW(bg)) == 1 ? "Artist" : "Album";
                        for (NpPage &q : l)
                            if (q.type == "Nowplaying" && q.bg != want)
                                q.bg = want;
                        npSave(l);
                    });
                    adw_preferences_group_add(ADW_PREFERENCES_GROUP(pages), bg);
                    rows->push_back(bg);
                }
            }
        });
    });
    GtkWidget *fmt = sui::group(page);
    sui::switchRow(fmt, "Show track format", "The format chip under the title.", [] { return S().propBool("nowPlayingFormat", true); },
                   [](bool on) { S().setSetting("nowPlayingFormat", Jv(on)); }, {"nowPlayingFormat"});
    sui::presentOver(dlg);
}

} // namespace loom::gtk
