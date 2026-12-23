#include "player.h"
#include "arc.h"
#include "spacing.h"

#include "lyrics.h"
#include "menus.h"
#include "muse.h"
#include "pages/lists.h"
#include "pages/settings.h"
#include "queue.h"
#include "signalpath.h"
#include "widgets.h"
#include "zones.h"
#include "nowplaying.h"
#include "queueextras.h"
#include "pages/detail_more.h"
#include "pages/pages.h"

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

// Roon's footer: a long press on Play / Pause stops the zone.
void holdToStop(GtkWidget *b)
{
    GtkGesture *lp = gtk_gesture_long_press_new();
    gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(lp), GTK_PHASE_CAPTURE);
    g_signal_connect(lp, "pressed", cb(+[](GtkGestureLongPress *g, double, double, gpointer) {
        gtk_gesture_set_state(GTK_GESTURE(g), GTK_EVENT_SEQUENCE_CLAIMED);
        S().call("stop");
    }), nullptr);
    gtk_widget_add_controller(b, GTK_EVENT_CONTROLLER(lp));
    setStepAction(b, [](const std::string &) { S().call("stop"); });
}

// Each transport button follows the zone's flags (canPause, canPrevious, canNext, canSkip; Play: something to play); Next turns into
// Skip on a skip-only stream and into the Back placeholder when neither is allowed; Stop shows for live radio and inputs.
void applyTransport(JsonObject *z, GtkWidget *play, GtkWidget *prev, GtkWidget *next, GtkWidget *stop)
{
    // Roon's transport (brooexposure Zone): Pause shows while playing or loading, enabled by IsPauseAllowed; otherwise
    // Play, enabled whenever there is something to play (play_sensitivity), not by IsPlayAllowed, which lands after the
    // state and greyed Play out for a moment on every pause.
    const std::string state = jstr(z, "state"), mode = jstr(z, "mode");
    const bool pauses = state == "playing" || state == "loading";
    const bool playable = mode == "Channel" ? jobj(z, "channel") != nullptr
                        : mode == "AudioInputTrack" ? jobj(z, "audioInput") != nullptr
                        : mode == "AudioInputChannel" ? false
                        : !jstr(jobj(z, "nowPlaying"), "title").empty();
    // Loom ARC streams from far away: a track that is still loading shows a spinner in the button (it still pauses).
    if (state != "loading" || !S().arcMode())
        gtk_button_set_icon_name(GTK_BUTTON(play), pauses ? "media-playback-pause-symbolic" : "media-playback-start-symbolic");
    else if (GtkWidget *child = gtk_button_get_child(GTK_BUTTON(play)); !child || !ADW_IS_SPINNER(child))
        gtk_button_set_child(GTK_BUTTON(play), adw_spinner_new());
    setKeyTip(play, pauses ? "Pause (Space)" : "Play (Space)");
    gtk_widget_set_sensitive(play, z && (pauses ? jbool(z, "canPause", true) : playable));
    gtk_widget_set_sensitive(prev, jbool(z, "canPrevious", true));
    const bool canNext = jbool(z, "canNext", true), canSkip = jbool(z, "canSkip");
    gtk_widget_set_sensitive(next, canNext || canSkip);
    setKeyTip(next, canNext ? "Next (Ctrl+K)" : canSkip ? "Skip" : "Back");
    gtk_widget_set_visible(stop, mode == "Channel" || hasPrefix(mode, "AudioInput"));
}

// --- seek ------------------------------------------------------------------------------------
struct Seek {
    GtkWidget *scale = nullptr, *elapsed = nullptr, *remain = nullptr, *wave = nullptr, *stack = nullptr;
    guint debounce = 0;
    double pending = -1;
    bool updating = false;
    std::vector<unsigned char> points;   // Roon's waveform: 2000 display points, 0..255
};

// A seek by the user (scale knob or waveform): show where it is, send one seek once it rests.
void seekPending(Seek *s, double v)
{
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
    if (s->wave)
        gtk_widget_queue_draw(s->wave);
}

// Roon's waveform seek bar: one bar per few pixels (the mean of the display points under it, never thinner
// than a hairline), the part before the position in the accent colour.
void drawWave(GtkDrawingArea *area, cairo_t *cr, int w, int h, gpointer ud)
{
    auto *s = static_cast<Seek *>(ud);
    if (s->points.empty() || w <= 0)
        return;
    GdkRGBA color;
    gtk_widget_get_color(GTK_WIDGET(area), &color);   // style.cpp: the accent
    const double len = jnum(S().nowPlaying(), "length");
    const double pos = s->pending >= 0 ? s->pending : S().position();
    const double frac = len > 0 ? std::clamp(pos / len, 0.0, 1.0) : 0.0;
    const int step = 4, barW = 3, n = std::max(1, w / step);
    const size_t total = s->points.size();
    for (int i = 0; i < n; ++i) {
        const size_t a = size_t(double(i) / n * double(total)), b = std::max(a + 1, size_t(double(i + 1) / n * double(total)));
        double sum = 0;
        size_t cnt = 0;
        for (size_t k = a; k < b && k < total; ++k, ++cnt)
            sum += s->points[k];
        const double amp = cnt ? sum / double(cnt) / 255.0 : 0.0;
        const double bh = std::max(2.0, amp * (h - 4));
        const double x = i * step + (w - n * step + 1) / 2.0;   // the first bar starts on the widget's left edge
        const bool played = (i + 0.5) / n <= frac;
        cairo_set_source_rgba(cr, color.red, color.green, color.blue, played ? 1.0 : 0.32);
        cairo_rectangle(cr, x, (h - bh) / 2.0, barW, bh);
        cairo_fill(cr);
    }
}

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
    s->stack = gtk_stack_new();
    gtk_stack_set_vhomogeneous(GTK_STACK(s->stack), FALSE);
    gtk_stack_add_named(GTK_STACK(s->stack), s->scale, "bar");
    s->wave = gtk_drawing_area_new();
    gtk_widget_add_css_class(s->wave, "np-wave");
    gtk_widget_set_name(s->wave, "np-wave");
    gtk_widget_set_size_request(s->wave, -1, 44);
    gtk_widget_set_hexpand(s->wave, TRUE);
    gtk_widget_set_cursor_from_name(s->wave, "pointer");
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(s->wave), drawWave, s, nullptr);
    GtkGesture *drag = gtk_gesture_drag_new();
    auto fromX = [s](GtkGesture *g, double dx) {
        double sx = 0, sy = 0;
        gtk_gesture_drag_get_start_point(GTK_GESTURE_DRAG(g), &sx, &sy);
        const double w = std::max(1, gtk_widget_get_width(s->wave));
        seekPending(s, std::clamp((sx + dx) / w, 0.0, 1.0) * jnum(S().nowPlaying(), "length"));
    };
    using FromX = decltype(fromX);
    auto *fx = new FromX(fromX);
    g_object_set_data_full(G_OBJECT(s->wave), "from-x", fx, +[](gpointer p) { delete static_cast<FromX *>(p); });
    g_signal_connect(drag, "drag-begin", cb(+[](GtkGestureDrag *g, double, double, gpointer ud) { (*static_cast<FromX *>(ud))(GTK_GESTURE(g), 0); }), fx);
    g_signal_connect(drag, "drag-update", cb(+[](GtkGestureDrag *g, double dx, double, gpointer ud) { (*static_cast<FromX *>(ud))(GTK_GESTURE(g), dx); }), fx);
    gtk_widget_add_controller(s->wave, GTK_EVENT_CONTROLLER(drag));
    setStepAction(s->wave, [s](const std::string &arg) { seekPending(s, std::atof(arg.c_str()) * jnum(S().nowPlaying(), "length")); });
    gtk_stack_add_named(GTK_STACK(s->stack), s->wave, "wave");
    gtk_box_append(GTK_BOX(box), s->stack);
    GtkWidget *times = hbox(0);
    s->elapsed = label("", {"caption", "numeric", "dim-label"});
    s->remain = label("", {"caption", "numeric", "dim-label"}, 1.0f);
    gtk_widget_set_hexpand(s->remain, TRUE);
    setMargins(times, 0, 0, 0, 0);   // the times sit under the ends of the bar, on the same edges as everything else in the column
    GtkWidget *loopIcon = gtk_image_new_from_icon_name("media-playlist-repeat-symbolic");
    GtkWidget *shuffleIcon = gtk_image_new_from_icon_name("media-playlist-shuffle-symbolic");
    for (GtkWidget *i : {loopIcon, shuffleIcon}) {
        gtk_image_set_pixel_size(GTK_IMAGE(i), 12);
        addClasses(i, {"dim-label"});
    }
    gtk_widget_set_name(loopIcon, "np-loop-status");
    gtk_widget_set_name(shuffleIcon, "np-shuffle-status");
    gtk_widget_set_margin_end(loopIcon, sp::xs);
    gtk_widget_set_margin_start(shuffleIcon, sp::xs);
    gtk_box_append(GTK_BOX(times), loopIcon);
    gtk_box_append(GTK_BOX(times), s->elapsed);
    gtk_box_append(GTK_BOX(times), s->remain);
    gtk_box_append(GTK_BOX(times), shuffleIcon);
    S().watch(times, "currentZone", [loopIcon, shuffleIcon] {
        JsonObject *z = S().currentZone();
        const std::string lp = jstr(z, "loop");
        const bool track = jstr(z, "mode").empty() || jstr(z, "mode") == "Track";
        gtk_widget_set_visible(loopIcon, track && (lp == "loop" || lp == "loop_one"));
        gtk_image_set_from_icon_name(GTK_IMAGE(loopIcon), lp == "loop_one" ? "media-playlist-repeat-song-symbolic" : "media-playlist-repeat-symbolic");
        gtk_widget_set_tooltip_text(loopIcon, lp == "loop_one" ? "Loop one" : "Loop");
        gtk_widget_set_visible(shuffleIcon, track && jbool(z, "shuffle"));
    });
    gtk_box_append(GTK_BOX(box), times);
    // The user moves the knob: show where it is, send one seek once it rests.
    g_signal_connect(s->scale, "change-value", cb(+[](GtkRange *, GtkScrollType, double v, gpointer ud) -> gboolean {
        seekPending(static_cast<Seek *>(ud), v);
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
        if (gtk_stack_get_visible_child(GTK_STACK(s->stack)) == s->wave)
            gtk_widget_queue_draw(s->wave);
    };
    // Roon's waveform when the Core has analysed the track, the plain bar otherwise.
    auto waveform = [s] {
        JsonObject *wf = S().propObj("waveform");
        JsonArray *pts = jarr(wf, "points");
        s->points.clear();
        if (jbool(wf, "available") && jlen(pts)) {
            s->points.reserve(jlen(pts));
            for (guint i = 0; i < jlen(pts); ++i)
                s->points.push_back(static_cast<unsigned char>(std::clamp<gint64>(json_array_get_int_element(pts, i), 0, 255)));
        }
        gtk_stack_set_visible_child_name(GTK_STACK(s->stack), s->points.empty() ? "bar" : "wave");
        gtk_widget_queue_draw(s->wave);
    };
    S().watch(box, "waveform", waveform);
    S().onEvent(box, "tick", [update](JsonObject *) { update(); });
    S().onEvent(box, "position", [update](JsonObject *) { update(); });
    S().watch(box, "nowPlaying", update);
    return box;
}

// --- zone popover ----------------------------------------------------------------------------
struct ZonePop {
    GtkWidget *pop, *box;
};

void zonePopRebuild(ZonePop *z) { fillZonePicker(z->box, z->pop); }

// --- volume popover --------------------------------------------------------------------------

struct VolPop {
    GtkWidget *pop, *box;
    gint64 userUntil = 0;
};

void volPopRebuild(VolPop *v)
{
    if (g_get_monotonic_time() < v->userUntil)
        return;   // she is dragging a slider: don't rebuild under her pointer
    if (auto *until = static_cast<gint64 *>(g_object_get_data(G_OBJECT(v->pop), "vol-busy-until")); until && g_get_monotonic_time() < *until)
        return;
    fillVolumePopup(v->box, v->pop);
}

} // namespace

GtkWidget *zoneButton(bool showName)
{
    if (arc::active())
        return arc::outputButton(showName);
    GtkWidget *mb = gtk_menu_button_new();
    gtk_widget_set_valign(mb, GTK_ALIGN_CENTER);
    GtkWidget *content = adw_button_content_new();
    gtk_menu_button_set_child(GTK_MENU_BUTTON(mb), content);
    auto *z = new ZonePop;
    z->pop = gtk_popover_new();
    adaptivePopover(z->pop, "Zones");
    z->box = vbox(sp::s);
    setMargins(z->box, sp::s);
    gtk_widget_set_size_request(z->box, 320, -1);
    gtk_popover_set_child(GTK_POPOVER(z->pop), z->box);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), z->pop);
    g_object_set_data_full(G_OBJECT(mb), "zonepop", z, +[](gpointer p) { delete static_cast<ZonePop *>(p); });
    on(z->pop, "show", [z] { zonePopRebuild(z); });
    auto update = [mb, content, z, showName] {
        JsonObject *cz = S().currentZone();
        const std::string name = cz ? jstr(cz, "name") : "No zone";
        adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(content), zoneIconName(jstr(cz, "iconKey")));
        adw_button_content_set_label(ADW_BUTTON_CONTENT(content), showName ? name.c_str() : "");
        adw_button_content_set_can_shrink(ADW_BUTTON_CONTENT(content), TRUE);
        gtk_widget_set_tooltip_text(mb, name.c_str());
        if (gtk_widget_get_visible(z->pop))
            zonePopRebuild(z);
    };
    S().watchMany(mb, {"currentZone", "zonesStable", "zones", "raatEndpoint"}, update);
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
    adaptivePopover(v->pop, "Volume");
    v->box = vbox(sp::s);
    setMargins(v->box, sp::s);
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
        const bool sleepBadge = jbool(S().currentZone(), "sleepPendingAtTrackEnd");
        gtk_widget_set_tooltip_text(mb, ("Volume " + volumeText(o) + (sleepBadge ? ". Playback will stop at the end of this track" : "")).c_str());
        if (sleepBadge)
            gtk_widget_add_css_class(mb, "sleep-badge");
        else
            gtk_widget_remove_css_class(mb, "sleep-badge");
        if (gtk_widget_get_visible(v->pop))
            volPopRebuild(v);
    };
    S().watchMany(mb, {"currentZone", "zoneSettings", "displays", "zoneDsp", "zoneSetup"}, update);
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
} // namespace

// Roon's Displays: one expander per display with "Display on" (Display now / Stop display for the selected zone), the
// start mode (Start on playback / Don't start on playback), enabled and lyrics switches and Rename display.
namespace {
std::set<std::string> &openDisplayRows()
{
    static std::set<std::string> open;
    return open;
}

void displayRow(GtkWidget *group, JsonObject *d, std::vector<GtkWidget *> &rows, bool showType)
{
    const std::string oid = jstr(d, "oid"), name = jstr(d, "name");
    const bool onHere = jbool(d, "activeOnCurrent"), elsewhere = jbool(d, "active") && !onHere, automatic = jbool(d, "automatic");
    GtkWidget *ex = adw_expander_row_new();
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(ex), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(ex), name.c_str());
    gtk_widget_set_name(ex, ("display-" + oid).c_str());
    std::string sub = onHere ? "Showing now" : elsewhere ? "Showing " + jstr(d, "activeZoneName") : automatic ? "Starts on playback" : "Off";
    if (!jbool(d, "enabled", true) && jbool(d, "supportsEnabled"))
        sub = "Disabled";
    adw_expander_row_set_subtitle(ADW_EXPANDER_ROW(ex), sub.c_str());
    adw_expander_row_add_prefix(ADW_EXPANDER_ROW(ex), gtk_image_new_from_icon_name(jstr(d, "typeRaw") == "cast" ? "video-display-symbolic" : "tv-symbolic"));
    if (showType && !jstr(d, "type").empty()) {   // Settings > Displays names the kind: Chromecast, RoonOS, Web display
        GtkWidget *kind = label(jstr(d, "type"), {"dim-label", "caption"});
        gtk_widget_set_valign(kind, GTK_ALIGN_CENTER);
        adw_expander_row_add_suffix(ADW_EXPANDER_ROW(ex), kind);
    }
    // ST-161: Roon's menu_display_settings as a menu on the row: Rename display, Disable / Enable display, Enable lyrics
    {
        GMenu *menu = g_menu_new();
        GSimpleActionGroup *ag = g_simple_action_group_new();
        const bool enabledNow = jbool(d, "enabled", true);
        auto item = [&](const std::string &label, const char *act, std::function<void()> fn, int checked = -1) {
            g_menu_append(menu, label.c_str(), (std::string("display.") + act).c_str());
            // checked >= 0: Roon's check item ("Enable lyrics" is ticked while lyrics are on)
            GSimpleAction *a = checked < 0 ? g_simple_action_new(act, nullptr) : g_simple_action_new_stateful(act, nullptr, g_variant_new_boolean(checked > 0));
            auto *f = new std::function<void()>(std::move(fn));
            g_signal_connect_data(a, "activate", G_CALLBACK(+[](GSimpleAction *, GVariant *, gpointer u) { (*static_cast<std::function<void()> *>(u))(); }), f,
                                  +[](gpointer u, GClosure *) { delete static_cast<std::function<void()> *>(u); }, GConnectFlags(0));
            g_action_map_add_action(G_ACTION_MAP(ag), G_ACTION(a));
            g_object_unref(a);
        };
        item("Rename display", "rename", [oid, name] {
            promptDialog("Rename display", "", "Display name", name, "Rename", [oid](const std::string &n) { S().call("renameDisplay", J{{"oid", oid}, {"name", n}}); });
        });
        if (jbool(d, "supportsEnabled"))
            item(enabledNow ? "Disable display" : "Enable display", "toggle", [oid, enabledNow] { S().call("setDisplayEnabled", J{{"oid", oid}, {"enabled", !enabledNow}}); });
        if (jbool(d, "supportsLyrics")) {
            const bool ly = jbool(d, "lyrics");
            item("Enable lyrics", "lyrics", [oid, ly] { S().call("setDisplayLyrics", J{{"oid", oid}, {"enabled", !ly}}); }, ly ? 1 : 0);
        }
        GtkWidget *mb = gtk_menu_button_new();
        gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(mb), "view-more-symbolic");
        gtk_menu_button_set_menu_model(GTK_MENU_BUTTON(mb), G_MENU_MODEL(menu));
        gtk_widget_set_valign(mb, GTK_ALIGN_CENTER);
        gtk_widget_set_tooltip_text(mb, "Display settings");
        gtk_widget_set_name(mb, ("display-menu-" + oid).c_str());
        addClasses(mb, {"flat"});
        gtk_widget_insert_action_group(mb, "display", G_ACTION_GROUP(ag));
        g_object_unref(ag);
        g_object_unref(menu);
        adw_expander_row_add_suffix(ADW_EXPANDER_ROW(ex), mb);
    }
    adw_expander_row_set_expanded(ADW_EXPANDER_ROW(ex), openDisplayRows().count(oid) > 0);
    on(ex, "notify::expanded", [ex, oid] {
        if (adw_expander_row_get_expanded(ADW_EXPANDER_ROW(ex)))
            openDisplayRows().insert(oid);
        else
            openDisplayRows().erase(oid);
    });

    // Display now / Stop display for the selected zone
    GtkWidget *now = adw_switch_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(now), "Display on");
    adw_action_row_set_subtitle(ADW_ACTION_ROW(now), esc(elsewhere ? "Showing " + jstr(d, "activeZoneName") + ". Turn on to show this zone instead." : onHere ? "Stop display" : "Display now").c_str());
    gtk_widget_set_name(now, ("display-now-" + oid).c_str());
    adw_switch_row_set_active(ADW_SWITCH_ROW(now), onHere);
    on(now, "notify::active", [now, oid] {
        S().call("setDisplayMode", J{{"oid", oid}, {"mode", adw_switch_row_get_active(ADW_SWITCH_ROW(now)) ? "now" : "stop"}});
    });
    adw_expander_row_add_row(ADW_EXPANDER_ROW(ex), now);

    GtkWidget *start = adw_combo_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(start), "When this zone plays");
    const char *items[] = {"Start on playback", "Don't start on playback", nullptr};
    GtkStringList *sl = gtk_string_list_new(items);
    adw_combo_row_set_model(ADW_COMBO_ROW(start), G_LIST_MODEL(sl));
    g_object_unref(sl);
    gtk_widget_set_name(start, ("display-start-" + oid).c_str());
    adw_combo_row_set_selected(ADW_COMBO_ROW(start), automatic ? 0 : 1);
    on(start, "notify::selected", [start, oid] {
        S().call("setDisplayMode", J{{"oid", oid}, {"mode", adw_combo_row_get_selected(ADW_COMBO_ROW(start)) == 0 ? "start" : "manual"}});
    });
    adw_expander_row_add_row(ADW_EXPANDER_ROW(ex), start);

    if (jbool(d, "supportsEnabled")) {
        // Roon's menu_display_settings: "Disable display" while enabled, "Enable display" while not
        const bool enabled = jbool(d, "enabled", true);
        GtkWidget *en = adw_button_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(en), enabled ? "Disable display" : "Enable display");
        gtk_widget_set_name(en, ("display-enabled-" + oid).c_str());
        on(en, "activated", [oid, enabled] { S().call("setDisplayEnabled", J{{"oid", oid}, {"enabled", !enabled}}); });
        adw_expander_row_add_row(ADW_EXPANDER_ROW(ex), en);
    }
    if (jbool(d, "supportsLyrics")) {
        GtkWidget *ly = adw_switch_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(ly), "Enable lyrics");
        gtk_widget_set_name(ly, ("display-lyrics-" + oid).c_str());
        adw_switch_row_set_active(ADW_SWITCH_ROW(ly), jbool(d, "lyrics"));
        on(ly, "notify::active", [ly, oid] { S().call("setDisplayLyrics", J{{"oid", oid}, {"enabled", bool(adw_switch_row_get_active(ADW_SWITCH_ROW(ly)))}}); });
        adw_expander_row_add_row(ADW_EXPANDER_ROW(ex), ly);
    }
    GtkWidget *ren = adw_action_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(ren), "Rename display");
    adw_action_row_add_suffix(ADW_ACTION_ROW(ren), gtk_image_new_from_icon_name("document-edit-symbolic"));
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(ren), TRUE);
    gtk_widget_set_name(ren, ("display-rename-" + oid).c_str());
    on(ren, "activated", [oid, name] {
        promptDialog("Rename display", "", "Display name", name, "Rename", [oid](const std::string &n) { S().call("renameDisplay", J{{"oid", oid}, {"name", n}}); });
    });
    adw_expander_row_add_row(ADW_EXPANDER_ROW(ex), ren);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(group), ex);
    rows.push_back(ex);
}
} // namespace

void buildDisplaysPage(GtkWidget *page, bool showType)
{
    GtkWidget *g = adw_preferences_group_new();
    GtkWidget *g2 = adw_preferences_group_new();
    adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g), "Displays");
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g));
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g2));
    adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g2), "Web display");
    {
        GtkWidget *about = label("Launch a Roon web display in a supported browser.", {"dim-label"});
        gtk_label_set_wrap(GTK_LABEL(about), TRUE);
        gtk_widget_set_margin_bottom(about, sp::s);
        adw_preferences_group_set_header_suffix(ADW_PREFERENCES_GROUP(g2), nullptr);
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g2), about);
    }
    S().watchMany(page, {"displays", "currentZone", "webDisplayUrl", "artBase"}, [g, g2, showType] {
        JsonObject *cz = S().currentZone();
        adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(g), cz ? esc("Show " + jstr(cz, "name") + " on a display.").c_str() : nullptr);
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
        for (guint i = 0; i < jlen(ds); ++i)
            displayRow(g, jat(ds, i), *rows, showType);
        if (!jlen(ds)) {
            GtkWidget *row = adw_action_row_new();
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), "No available displays");
            adw_action_row_set_subtitle(ADW_ACTION_ROW(row), "Open the Web display address below in a browser, or enable a display in Roon.");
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
            // "Copy link" puts the URL on the clipboard ("Copied to clipboard")
            GtkWidget *copy = gtk_button_new_with_label("Copy link");
            gtk_widget_set_valign(copy, GTK_ALIGN_CENTER);
            gtk_widget_set_name(copy, "web-display-copy");
            onClick(copy, [copy, url] {
                gdk_clipboard_set_text(gtk_widget_get_clipboard(copy), url.c_str());
                app().toast("Copied to clipboard");
            });
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), copy);
            GtkWidget *open = gtk_button_new_with_label("Open");
            gtk_widget_set_valign(open, GTK_ALIGN_CENTER);
            onClick(open, [url] { app().openUri(url); });
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), open);
            adw_preferences_group_add(ADW_PREFERENCES_GROUP(g2), row);
            rows2->push_back(row);
        }
    });
}

void openDisplays()
{
    GtkWidget *page;
    AdwDialog *dlg = simpleDialog("Displays", 480, &page);
    buildDisplaysPage(page, false);
    app().present(dlg);
}

void openDsp() { openMuse(); }

// ============================================================================================
// Now Playing pages
// ============================================================================================
namespace {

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
    setMargins(l->list, sp::m, 0, sp::xl, 0);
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
    on(sc, "scroll-begin", [l] {
        l->userUntil = g_get_monotonic_time() + 4000000;
        if (auto *j = static_cast<GtkWidget *>(g_object_get_data(G_OBJECT(l->scroll), "jump")))
            gtk_widget_set_visible(j, !l->lines.empty());
    });
    g_signal_connect(sc, "scroll", cb(+[](GtkEventControllerScroll *, double, double, gpointer ud) -> gboolean {
        auto *l = static_cast<LyricsView *>(ud);
        l->userUntil = g_get_monotonic_time() + 4000000;
        if (auto *j = static_cast<GtkWidget *>(g_object_get_data(G_OBJECT(l->scroll), "jump")))
            gtk_widget_set_visible(j, !l->lines.empty());
        return FALSE;
    }), l);
    gtk_widget_add_controller(l->scroll, sc);
    l->plain = label("", {"lyrics-plain"});
    gtk_label_set_wrap(GTK_LABEL(l->plain), TRUE);
    gtk_label_set_selectable(GTK_LABEL(l->plain), TRUE);
    setMargins(l->plain, sp::xl);
    GtkWidget *plainScroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(plainScroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(plainScroll), l->plain);
    l->stack = stateStack(l->scroll, statusPage("loom-lyrics-symbolic", "No lyrics for this track."));
    gtk_stack_add_named(GTK_STACK(l->stack), plainScroll, "plain");
    GtkWidget *lyHead = label("Lyrics", {"title-2"});
    setMargins(lyHead, sp::s, sp::m, 0, sp::m);
    gtk_box_append(GTK_BOX(l->root), lyHead);
    GtkWidget *lyOv = gtk_overlay_new();
    gtk_overlay_set_child(GTK_OVERLAY(lyOv), l->stack);
    gtk_widget_set_vexpand(lyOv, TRUE);
    // after the user scrolls, a button brings the current line back
    GtkWidget *jump = gtk_button_new();
    GtkWidget *jc = adw_button_content_new();
    adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(jc), "find-location-symbolic");
    adw_button_content_set_label(ADW_BUTTON_CONTENT(jc), "Jump to current line");
    gtk_button_set_child(GTK_BUTTON(jump), jc);
    addClasses(jump, {"pill", "osd"});
    gtk_widget_set_halign(jump, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(jump, GTK_ALIGN_END);
    gtk_widget_set_margin_bottom(jump, sp::m);
    gtk_widget_set_name(jump, "lyrics-jump");
    gtk_widget_set_visible(jump, FALSE);
    onClick(jump, [l, jump] {
        l->userUntil = 0;
        gtk_widget_set_visible(jump, FALSE);
        lyricsFollow(l, true);
    });
    gtk_overlay_add_overlay(GTK_OVERLAY(lyOv), jump);
    g_object_set_data(G_OBJECT(l->scroll), "jump", jump);
    gtk_box_append(GTK_BOX(l->root), lyOv);
    l->source = label("", {"dim-label", "caption"}, 0.5f);
    setMargins(l->source, sp::s, sp::m, sp::s, sp::m);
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

struct TextPage {
    GtkWidget *root, *overline, *heading, *about, *chips, *body, *source, *mentions;
    std::string mentionsHeading;
    std::vector<std::tuple<std::string, std::string, std::string>> texts;
    std::vector<JsonArray *> mentionLists;
    JsonArray *raw = nullptr;
    guint cur = 0;
};

void textPageShow(TextPage *t)
{
    if (t->texts.empty()) {
        linkLabelSet(t->body, "");
        gtk_label_set_text(GTK_LABEL(t->source), "");
        return;
    }
    const size_t at = std::min<size_t>(t->cur, t->texts.size() - 1);
    const auto &[text, src, author] = t->texts[at];
    linkLabelSet(t->body, markdownToPango(text) + (author.empty() ? "" : "\n\n - " + esc(author)));
    gtk_label_set_text(GTK_LABEL(t->source), ("From " + src).c_str());
    clearChildren(t->mentions);
    if (GtkWidget *m = npMentions(t->mentionsHeading, at < t->mentionLists.size() ? t->mentionLists[at] : nullptr))
        gtk_box_append(GTK_BOX(t->mentions), m);
}

GtkWidget *textPage(const char *overline, std::initializer_list<const char *> props, const char *aboutHeading, const char *mentionsHeading, GtkWidget *extra,
                    std::function<std::pair<std::string, JsonArray *>()> data)
{
    auto *t = new TextPage;
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    t->root = vbox(sp::m);
    setMargins(t->root, sp::l);
    g_object_set_data_full(G_OBJECT(t->root), "tp", t, +[](gpointer p) { delete static_cast<TextPage *>(p); });
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), t->root);
    t->overline = label(overline, {"accent", "caption-heading"});
    t->heading = label("", {"title-1"});
    gtk_label_set_wrap(GTK_LABEL(t->heading), TRUE);
    t->about = label(aboutHeading, {"heading"});
    t->mentionsHeading = mentionsHeading;
    t->mentions = vbox(0);
    t->chips = adw_toggle_group_new();
    gtk_widget_set_halign(t->chips, GTK_ALIGN_START);
    t->body = linkLabel("", {"np-text", "prose"});
    gtk_label_set_max_width_chars(GTK_LABEL(t->body), 1);
    t->source = label("", {"dim-label", "caption"});
    if (std::string(overline) == "Artist bio")
        gtk_box_append(GTK_BOX(t->root), npBioHeader());
    for (GtkWidget *w : {t->overline, t->heading, t->about, t->chips, t->body, t->source, t->mentions})
        gtk_box_append(GTK_BOX(t->root), w);
    if (extra)
        gtk_box_append(GTK_BOX(t->root), extra);
    on(t->chips, "notify::active", [t] {
        t->cur = adw_toggle_group_get_active(ADW_TOGGLE_GROUP(t->chips));
        textPageShow(t);
    });
    S().watchMany(t->root, props, [t, data] {
        auto [heading, arr] = data();
        gtk_label_set_text(GTK_LABEL(t->heading), heading.c_str());
        t->texts.clear();
        t->mentionLists.clear();
        for (guint i = 0; i < jlen(arr); ++i) {
            JsonObject *o = jat(arr, i);
            if (jstr(o, "text").empty())
                continue;
            const std::string src = jstr(o, "source").empty() ? "Roon" : jstr(o, "source");
            t->texts.emplace_back(jstr(o, "text"), jstr(o, "language").empty() ? src : src + " " + jstr(o, "language"), jstr(o, "author"));
            t->mentionLists.push_back(jarr(o, "mentions"));
        }
        adw_toggle_group_remove_all(ADW_TOGGLE_GROUP(t->chips));
        for (const auto &tx : t->texts) {
            AdwToggle *tg = adw_toggle_new();
            adw_toggle_set_label(tg, std::get<1>(tx).c_str());
            adw_toggle_group_add(ADW_TOGGLE_GROUP(t->chips), tg);
        }
        gtk_widget_set_visible(t->chips, t->texts.size() > 1);
        gtk_widget_set_visible(t->about, t->texts.size() > 1);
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
    GtkWidget *row = hbox(sp::m);
    // The bar's content sits on the page gutter, like every block above it. The bottom sheet's button around it has no padding or border
    // under any theme (style.cpp's layout sheet says so above a theme's own button rules), so the gutter is simply the row's margin. (It was
    // read off the laid-out row in an idle after map, which a layout still settling could catch: 18 px instead of 24 on some starts.)
    setMargins(row, sp::s, sp::gutter, sp::s, sp::gutter);
    auto fitBar = [row] {
        const int g = windowCollapsed() ? sp::gutterNarrow : sp::gutter;
        gtk_widget_set_margin_start(row, g);
        gtk_widget_set_margin_end(row, g);
    };
    fitBar();
    onCollapsedChanged(row, fitBar);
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
    // The tools read as one capsule: zone, the signal path light with its words, volume. All three share one height.
    m_wideOnly = hbox(0);
    m_zoneBtn = zoneButton(true);
    m_volBtn = volumeButton(false);
    gtk_box_append(GTK_BOX(m_wideOnly), m_zoneBtn);
    gtk_box_append(GTK_BOX(m_wideOnly), signalDot(true));
    gtk_box_append(GTK_BOX(m_wideOnly), m_volBtn);
    gtk_widget_add_css_class(m_wideOnly, "mini-tools");
    gtk_widget_add_css_class(m_wideOnly, "linked");
    gtk_widget_set_valign(m_wideOnly, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(row), m_wideOnly);
    GtkWidget *prev = transportButton("media-skip-backward-symbolic", "Previous (Ctrl+J)", [] { S().call("previous"); });
    GtkWidget *play = iconButton("media-playback-start-symbolic", "Play", {"circular", "play-button"});
    gtk_widget_set_name(play, "mini-play");
    onClick(play, [] { S().call("playpause"); });
    holdToStop(play);
    // Roon's Next is Skip on a skip-only stream and a Back placeholder when neither is allowed
    GtkWidget *next = transportButton("media-skip-forward-symbolic", "Next (Ctrl+K)", [] {
        JsonObject *z = S().currentZone();
        S().call(!jbool(z, "canNext", true) && jbool(z, "canSkip") ? "skip" : "next");
    });
    gtk_widget_set_name(next, "mini-next");
    GtkWidget *stop = transportButton("media-playback-stop-symbolic", "Stop", [] { S().call("stop"); });
    gtk_widget_set_name(stop, "mini-stop");
    // narrow windows drop the capsule: the light alone stays, beside the transport
    m_narrowDot = signalDot();
    gtk_widget_set_visible(m_narrowDot, FALSE);
    gtk_box_append(GTK_BOX(row), m_narrowDot);
    GtkWidget *miniTransport = hbox(sp::toolbar);
    gtk_widget_add_css_class(miniTransport, "mini-transport");
    gtk_widget_set_valign(miniTransport, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(miniTransport), prev);
    gtk_box_append(GTK_BOX(miniTransport), play);
    gtk_box_append(GTK_BOX(miniTransport), stop);
    gtk_box_append(GTK_BOX(miniTransport), next);
    gtk_box_append(GTK_BOX(row), miniTransport);
    // NP-03 / ZN-13: with no zone at all, only "No audio devices found" and "Audio"
    GtkWidget *noAudio = hbox(sp::m);
    gtk_widget_set_name(noAudio, "mini-no-audio");
    gtk_widget_set_halign(noAudio, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(noAudio, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(noAudio), label("No audio devices found", {"heading"}));
    GtkWidget *audioBtn = gtk_button_new_with_label("Audio");
    addClasses(audioBtn, {"pill-small"});
    gtk_widget_set_name(audioBtn, "mini-audio");
    onClick(audioBtn, [this] { popupZones(); });
    gtk_box_append(GTK_BOX(noAudio), audioBtn);
    gtk_widget_set_visible(noAudio, FALSE);
    gtk_overlay_add_overlay(GTK_OVERLAY(m_bar), noAudio);
    GtkWidget *progress = gtk_progress_bar_new();
    gtk_widget_add_css_class(progress, "mini-progress");
    gtk_widget_set_valign(progress, GTK_ALIGN_START);
    gtk_widget_set_can_target(progress, FALSE);
    gtk_overlay_add_overlay(GTK_OVERLAY(m_bar), progress);
    installRadioAlerts(m_bar);   // the "Coming up" bar and the play toast with Undo
    installPlaylistDuplicateWarning();

    auto updateBar = [art, title, artists, play, prev, next, stop, noAudio, row] {
        Store &s = S();
        JsonObject *np = s.nowPlaying();
        JsonObject *info = s.propObj("nowPlayingInfo");
        const std::string t = jstr(np, "title");
        const std::string link = s.propStr("publicLink");
        JsonObject *zz = s.currentZone();
        const std::string mode = jstr(zz, "mode");
        const bool noZones = link == "connected" && !jlen(s.propArr("zones"));
        gtk_widget_set_visible(noAudio, noZones);
        gtk_widget_set_opacity(row, noZones ? 0.0 : 1.0);
        gtk_widget_set_can_target(row, !noZones);
        if (mode == "Channel") {   // NP-02: a live radio channel
            JsonObject *ch = jobj(zz, "channel");
            linkLabelSet(title, esc(jstr(ch, "name")));
            linkLabelSet(artists, esc(jstr(ch, "subtitle").empty() ? jstr(ch, "title") : jstr(ch, "subtitle")));
        } else if (hasPrefix(mode, "AudioInput")) {
            JsonObject *in = jobj(zz, "audioInput");
            linkLabelSet(title, esc(jstr(in, "twoLine1").empty() ? jstr(in, "displayName") : jstr(in, "twoLine1")));
            linkLabelSet(artists, esc(jstr(in, "twoLine2")));
        } else if (t.empty()) {
            const char *msg = arc::active() && jbool(arc::obj("offline"), "active") ? "Nothing playing" : link == "pairing" ? "Enable Loom in Roon" : link == "connected" ? "Nothing playing" : link == "searching" ? "Looking for your Roon Server" : link == "offline" ? "Waiting for your Roon Server" : "Connecting";
            linkLabelSet(title, esc(msg));
            linkLabelSet(artists, link == "pairing" ? esc("Settings › Extensions › Loom › Enable") : std::string());
        } else {
            linkLabelSet(title, titleMarkup(t, jstr(info, "albumKey")));
            JsonArray *perf = jarr(info, "performedBy");
            if (jlen(perf))
                linkLabelSet(artists, peopleMarkup(perf));
            else
                linkLabelSet(artists, esc(jstr(np, "artist")));
            linkLabelPeopleMenu(artists, perf);
        }
        gtk_widget_set_visible(artists, !std::string(gtk_label_get_text(GTK_LABEL(artists))).empty());
        coverSetKey(art, mode == "Channel" ? jstr(jobj(zz, "channel"), "image") : hasPrefix(mode, "AudioInput") ? jstr(jobj(zz, "audioInput"), "image") : jstr(np, "image"));
        applyTransport(zz, play, prev, next, stop);
    };
    s.watchMany(m_bar, {"nowPlaying", "nowPlayingInfo", "publicLink", "currentZone", "zones"}, updateBar);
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
    s.watch(hdrTitle, arc::active() ? "arc:outputs" : "currentZone", [hdrTitle] {
        adw_window_title_set_subtitle(ADW_WINDOW_TITLE(hdrTitle), (arc::active() ? arc::outputName() : jstr(S().currentZone(), "name")).c_str());
    });

    // player column
    GtkWidget *pcol = vbox(sp::m);
    gtk_widget_add_css_class(pcol, "np-player");
    gtk_widget_set_valign(pcol, GTK_ALIGN_CENTER);
    setMargins(pcol, sp::s, sp::xl, sp::l, sp::xl);
    GtkWidget *clamp = adw_clamp_new();
    adw_clamp_set_maximum_size(ADW_CLAMP(clamp), 440);
    GtkWidget *frame = gtk_aspect_frame_new(0.5f, 0.5f, 1.0f, FALSE);
    GtkWidget *npCover = cover("", -1, CoverShape::Square, "audio-x-generic-symbolic", "large");
    gtk_widget_set_size_request(npCover, 160, 160);
    gtk_aspect_frame_set_child(GTK_ASPECT_FRAME(frame), npCover);
    adw_clamp_set_child(ADW_CLAMP(clamp), frame);
    gtk_widget_set_vexpand(clamp, TRUE);
    // the gallery strip beside the cover (images and PDFs; rotates the art when that setting is on)
    // A spacer as wide as the strip on the other side keeps the cover on the column's centre line, over the title and the controls.
    GtkWidget *artRow = hbox(sp::s);
    gtk_widget_set_hexpand(clamp, TRUE);
    GtkWidget *strip = npGalleryStrip(npCover);
    GtkWidget *balance = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GtkSizeGroup *sg = gtk_size_group_new(GTK_SIZE_GROUP_HORIZONTAL);
    gtk_size_group_add_widget(sg, strip);
    gtk_size_group_add_widget(sg, balance);
    g_object_set_data_full(G_OBJECT(artRow), "balance-group", sg, g_object_unref);
    g_object_bind_property(strip, "visible", balance, "visible", G_BINDING_SYNC_CREATE);
    gtk_box_append(GTK_BOX(artRow), balance);
    gtk_box_append(GTK_BOX(artRow), clamp);
    gtk_box_append(GTK_BOX(artRow), strip);
    gtk_widget_set_vexpand(artRow, TRUE);
    gtk_box_append(GTK_BOX(pcol), artRow);
    GtkWidget *info = vbox(sp::xs);
    GtkWidget *modeHeader = npModeHeader();
    gtk_box_append(GTK_BOX(info), modeHeader);
    gtk_box_append(GTK_BOX(info), npStatusLine());
    GtkWidget *tRow = hbox(sp::s);
    GtkWidget *npTitle = linkLabel("", {"title-2", "np-title"}, 0.5f);
    gtk_label_set_justify(GTK_LABEL(npTitle), GTK_JUSTIFY_CENTER);
    gtk_label_set_max_width_chars(GTK_LABEL(npTitle), 1);
    gtk_label_set_lines(GTK_LABEL(npTitle), 3);
    gtk_label_set_ellipsize(GTK_LABEL(npTitle), PANGO_ELLIPSIZE_END);
    gtk_widget_set_hexpand(npTitle, TRUE);
    // Roon's heart cycles favorite, then banned (where bans are supported), then none
    GtkWidget *heart = heartButton(false, [](bool) {
        JsonObject *info = S().propObj("nowPlayingInfo");
        const std::string oid = jstr(info, "oid");
        if (oid.empty())
            return;
        if (jbool(info, "banned"))
            S().call("trackAction", J{{"oid", oid}, {"action", "unban"}});
        else if (jbool(info, "favorite"))
            S().call("trackAction", J{{"oid", oid}, {"action", jbool(S().propObj("libraryStatus"), "supportsGlobalBans", true) ? "ban" : "unfavorite"}});
        else
            S().call("trackAction", J{{"oid", oid}, {"action", "favorite"}});
    });
    gtk_widget_set_name(heart, "np-heart");
    GtkWidget *npMore = iconButton("view-more-symbolic", "More", {"flat", "circular"});
    onClick(npMore, [npMore] {
        JsonObject *info = S().propObj("nowPlayingInfo");
        JsonObject *np = S().nowPlaying();
        openItemMenu(npMore, "track", jstr(info, "oid"), J{{"title", jstr(np, "title")}, {"subtitle", jstr(np, "artist")}, {"image", jstr(np, "image")}, {"context", "nowPlaying"}});
    });
    // Title centred between the heart and ⋯ (Nocturne / Amberol style).
    gtk_box_append(GTK_BOX(tRow), heart);
    gtk_box_append(GTK_BOX(tRow), npTitle);
    // Roon Radio's thumbs down for the playing track (only while radio put it there)
    gtk_box_append(GTK_BOX(tRow), radioFeedbackButton([] { return currentRadioRowId(); }));
    gtk_box_append(GTK_BOX(tRow), npMore);
    gtk_box_append(GTK_BOX(info), tRow);
    GtkWidget *onAlbum = linkLabel("", {"np-album"}, 0.5f);
    gtk_label_set_justify(GTK_LABEL(onAlbum), GTK_JUSTIFY_CENTER);
    gtk_label_set_max_width_chars(GTK_LABEL(onAlbum), 1);
    gtk_box_append(GTK_BOX(info), onAlbum);
    GtkWidget *credits = vbox(sp::xs);
    gtk_box_append(GTK_BOX(info), credits);
    GtkWidget *morePeople = gtk_button_new_with_label("More...");
    addClasses(morePeople, {"flat", "caption"});
    gtk_widget_set_halign(morePeople, GTK_ALIGN_CENTER);
    gtk_widget_set_name(morePeople, "np-performers-more");
    onClick(morePeople, [morePeople] { npPerformersMenu(morePeople); });
    gtk_box_append(GTK_BOX(info), morePeople);
    gtk_box_append(GTK_BOX(info), npInfoExtras());
    GtkWidget *fmt = label("", {"format-chip"});
    gtk_widget_set_halign(fmt, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_top(fmt, sp::xs);
    // the format and the signal path light read as one line under the credits
    GtkWidget *fmtRow = hbox(sp::s);
    gtk_widget_set_halign(fmtRow, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_top(fmtRow, sp::xs);
    gtk_widget_set_margin_top(fmt, 0);
    GtkWidget *npLight = signalDot(true);
    gtk_widget_add_css_class(npLight, "signal-pill-solo");
    gtk_box_append(GTK_BOX(fmtRow), fmt);
    gtk_box_append(GTK_BOX(fmtRow), npLight);
    gtk_box_append(GTK_BOX(info), fmtRow);
    gtk_box_append(GTK_BOX(pcol), info);
    gtk_box_append(GTK_BOX(pcol), seekBar());

    GtkWidget *transport = hbox(sp::m);
    gtk_widget_set_halign(transport, GTK_ALIGN_CENTER);
    GtkWidget *shuffle = gtk_toggle_button_new();
    gtk_button_set_icon_name(GTK_BUTTON(shuffle), "media-playlist-shuffle-symbolic");
    addClasses(shuffle, {"flat", "circular"});
    gtk_widget_set_valign(shuffle, GTK_ALIGN_CENTER);
    gtk_widget_set_tooltip_text(shuffle, "Shuffle");
    GtkWidget *bigPrev = transportButton("media-skip-backward-symbolic", "Previous (Ctrl+J)", [] { S().call("previous"); });
    GtkWidget *bigPlay = iconButton("media-playback-start-symbolic", "Play", {"circular", "suggested-action", "np-play"});
    onClick(bigPlay, [] { S().call("playpause"); });
    holdToStop(bigPlay);
    GtkWidget *bigNext = transportButton("media-skip-forward-symbolic", "Next (Ctrl+K)", [] {
        JsonObject *z = S().currentZone();
        S().call(!jbool(z, "canNext", true) && jbool(z, "canSkip") ? "skip" : "next");
    });
    GtkWidget *bigStop = transportButton("media-playback-stop-symbolic", "Stop", [] { S().call("stop"); });
    GtkWidget *loop = gtk_toggle_button_new();
    gtk_button_set_icon_name(GTK_BUTTON(loop), "media-playlist-repeat-symbolic");
    addClasses(loop, {"flat", "circular"});
    gtk_widget_set_valign(loop, GTK_ALIGN_CENTER);
    for (GtkWidget *w : {shuffle, bigPrev, bigPlay, bigStop, bigNext, loop})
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
    GtkWidget *tools = hbox(sp::s);
    gtk_widget_set_halign(tools, GTK_ALIGN_CENTER);
    GtkWidget *npZone = zoneButton(true), *npVolume = volumeButton(true);
    gtk_widget_set_name(npZone, "np-zone-button");
    gtk_widget_set_name(npVolume, "np-volume-button");
    gtk_box_append(GTK_BOX(tools), npZone);
    gtk_box_append(GTK_BOX(tools), npVolume);
    gtk_box_append(GTK_BOX(pcol), tools);

    auto updateNp = [npCover, npTitle, heart, npMore, onAlbum, credits, fmt, backdrop, tRow, morePeople] {
        Store &s = S();
        JsonObject *np = s.nowPlaying();
        JsonObject *info = s.propObj("nowPlayingInfo");
        const std::string t = jstr(np, "title");
        JsonObject *zz = s.currentZone();
        const std::string mode = jstr(zz, "mode");
        const bool special = mode == "Channel" || hasPrefix(mode, "AudioInput");
        gtk_widget_set_visible(tRow, !special);
        coverSetKey(npCover, mode == "Channel" ? jstr(jobj(zz, "channel"), "image") : hasPrefix(mode, "AudioInput") ? jstr(jobj(zz, "audioInput"), "image") : jstr(np, "image"));
        // an interesting performance shows the work's title as a link (NP-28)
        JsonObject *comp = jobj(info, "composition");
        if (!jstr(comp, "key").empty() && !jstr(comp, "title").empty() && !t.empty())
            linkLabelSet(npTitle, "<a href=\"" + esc(href("work", jstr(comp, "key"))) + "\">" + esc(jstr(comp, "title")) + "</a>");
        else
            linkLabelSet(npTitle, t.empty() ? esc("Nothing playing") : titleMarkup(t, jstr(info, "albumKey")));
        heartSet(heart, jbool(info, "favorite") || jbool(info, "banned"));
        gtk_widget_set_tooltip_text(heart, jbool(info, "banned") ? "Banned" : jbool(info, "favorite") ? "Favorite" : "Add to favorites");
        if (jbool(info, "banned"))
            gtk_widget_add_css_class(heart, "error");
        else
            gtk_widget_remove_css_class(heart, "error");
        gtk_widget_set_visible(heart, !jstr(info, "oid").empty() && !t.empty());
        gtk_widget_set_visible(npMore, !jstr(info, "oid").empty() && !t.empty());
        const std::string albumTitle = jstr(info, "albumTitle").empty() ? jstr(np, "album") : jstr(info, "albumTitle");
        JsonObject *npf = s.propObj("nowPlayingFile");
        if (!albumTitle.empty() && !t.empty() && jbool(npf, "isShow")) {
            // a live show: "<artist> - <album>" (the show line follows in the extras)
            const std::string key = jstr(info, "albumKey");
            JsonArray *mp = jarr(info, "mainPerformers");
            linkLabelSet(onAlbum, (jlen(mp) ? peopleMarkup(mp) + " - " : std::string()) + (key.empty() ? esc(albumTitle) : "<a href=\"" + esc(href("album", key)) + "\">" + esc(albumTitle) + "</a>"));
        } else if (!albumTitle.empty() && !t.empty()) {
            const std::string key = jstr(info, "albumKey");
            linkLabelSet(onAlbum, "On " + (key.empty() ? esc(albumTitle) : "<a href=\"" + esc(href("album", key)) + "\">" + esc(albumTitle) + "</a>"));
        } else {
            linkLabelSet(onAlbum, "");
        }
        gtk_widget_set_visible(onAlbum, !albumTitle.empty() && !t.empty() && !special);
        clearChildren(credits);
        guint people = 0;
        for (const char *f : {"performedBy", "composedBy", "arrangedBy", "lyricsBy"})
            people += jlen(jarr(info, f));
        gtk_widget_set_visible(morePeople, !t.empty() && !special && people > 3);
        if (!t.empty() && !special) {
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
        gtk_widget_set_visible(fmt, !f.empty() && !t.empty() && s.propBool("nowPlayingFormat", true) && !jobj(npf, "file") && !special);
        // Backdrop: the blurred cover (Roon's albumblurbg, the page's default `bg` "Album"), or Loom's own extra, the
        // artist's photo, when Now playing's background is "Artist".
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
    s.watchMany(pcol, {"nowPlaying", "nowPlayingInfo", "composerCredits", "nowPlayingFormat", "nowPlayingPages", "nowPlayingArtist", "nowPlayingFile", "currentZone"}, updateNp);
    s.watch(pcol, "currentZone", [bigPlay, loop, shuffle, bigPrev, bigNext, bigStop] {
        JsonObject *z = S().currentZone();
        applyTransport(z, bigPlay, bigPrev, bigNext, bigStop);
        const std::string lp = jstr(z, "loop");
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(loop), !lp.empty() && lp != "disabled");
        gtk_button_set_icon_name(GTK_BUTTON(loop), lp == "loop_one" ? "media-playlist-repeat-song-symbolic" : "media-playlist-repeat-symbolic");
        gtk_widget_set_tooltip_text(loop, lp == "loop_one" ? "Loop one" : lp == "loop" ? "Loop" : "Loop off");
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(shuffle), jbool(z, "shuffle"));
    });

    // details: Queue / Lyrics / Credits / Composition / Review / Artist bio
    GtkWidget *dcol = vbox(sp::s);
    gtk_widget_add_css_class(dcol, "np-details");
    setMargins(dcol, sp::s, sp::l, sp::m, sp::s);
    m_details = adw_view_stack_new();
    adw_view_stack_set_vhomogeneous(ADW_VIEW_STACK(m_details), FALSE);
    gtk_widget_set_vexpand(m_details, TRUE);
    GtkWidget *switcher = adw_inline_view_switcher_new();
    adw_inline_view_switcher_set_stack(ADW_INLINE_VIEW_SWITCHER(switcher), ADW_VIEW_STACK(m_details));
    adw_inline_view_switcher_set_can_shrink(ADW_INLINE_VIEW_SWITCHER(switcher), TRUE);
    gtk_widget_add_css_class(switcher, "flat");
    gtk_widget_set_halign(switcher, GTK_ALIGN_CENTER);
    // a phone has no room for eight words (they shrank to "…" each): its tabs are the pages' icons, their names in the tooltips
    auto switcherMode = [switcher] {
        adw_inline_view_switcher_set_display_mode(ADW_INLINE_VIEW_SWITCHER(switcher),
                                                  windowCollapsed() ? ADW_INLINE_VIEW_SWITCHER_ICONS : ADW_INLINE_VIEW_SWITCHER_LABELS);
    };
    switcherMode();
    onCollapsedChanged(switcher, switcherMode);
    gtk_box_append(GTK_BOX(dcol), switcher);
    gtk_box_append(GTK_BOX(dcol), m_details);
    // NP-49: the blurred cover behind each page as Roon dims it: 85% black on art pages (queue, disc), 98% on text pages (lyrics, credits,
    // review, composition, bio) and plain black behind Clean (the artist photo page).
    on(m_details, "notify::visible-child-name", [this, backdrop] {
        const char *n = adw_view_stack_get_visible_child_name(ADW_VIEW_STACK(m_details));
        const std::string name = n ? n : "";
        const bool clean = name == "photo", text = name == "lyrics" || name == "credits" || name == "review" || name == "composition" || name == "bio";
        for (const char *c : {"np-bg-text", "np-bg-clean"})
            gtk_widget_remove_css_class(backdrop, c);
        if (clean)
            gtk_widget_add_css_class(backdrop, "np-bg-clean");
        else if (text)
            gtk_widget_add_css_class(backdrop, "np-bg-text");
    });

    struct PageSpec {
        const char *name, *title, *icon, *type;
        GtkWidget *w;
    };
    auto *specs = new std::vector<PageSpec>{
        {"queue", "Queue", "view-list-symbolic", "", queuePage()},
        {"lyrics", "Lyrics", "loom-lyrics-symbolic", "Lyrics", lyricsPage()},
        {"credits", "Credits", "system-users-symbolic", "Credits", npCreditsPage()},
        {"disc", "Disc art", "media-optical-symbolic", "Disc", npDiscPage()},
        {"photo", "Artist photo", "camera-photo-symbolic", "Clean", npArtistPhotoPage()},
        {"composition", "Composition", "audio-x-generic-symbolic", "Composition",
         textPage("Composition", {"nowPlayingInfo", "nowPlaying"}, "About this composition", "Mentioned in this description", nullptr, [] {
             JsonObject *c = jobj(S().propObj("nowPlayingInfo"), "composition");
             return std::make_pair(jstr(c, "title").empty() ? jstr(S().nowPlaying(), "title") : jstr(c, "title"), jarr(c, "texts"));
         })},
        {"review", "Review", "document-edit-symbolic", "Review",
         textPage("Album review", {"nowPlayingInfo", "nowPlaying"}, "About this album", "Mentioned in this review", npReviewFacts(), [] {
             JsonObject *i = S().propObj("nowPlayingInfo");
             return std::make_pair(jstr(i, "albumTitle").empty() ? jstr(S().nowPlaying(), "album") : jstr(i, "albumTitle"), jarr(i, "review"));
         })},
        {"bio", "Artist bio", "avatar-default-symbolic", "Bio",
         textPage("Artist bio", {"nowPlayingArtist"}, "About this artist", "Mentioned in this biography", npBioFacts(), [] {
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
                return !creditGroups().empty() || jlen(jarr(s.propObj("nowPlayingFile"), "credits")) > 0;
            if (type == "Disc")
                return !jstr(s.propObj("nowPlayingFile"), "discImage").empty();
            if (type == "Clean")
                return jlen(jarr(s.propObj("nowPlayingFile"), "performers")) > 0;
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
    s.watchMany(m_details, {"nowPlayingPages", "nowPlayingInfo", "nowPlayingArtist", "composerCredits", "nowPlayingFile"}, updatePages);
    // NP-25: Right / Page Down the next page, Left / Page Up the one before, Home / End the first / last, Escape closes
    {
        GtkEventController *keys = gtk_event_controller_key_new();
        g_signal_connect(keys, "key-pressed", cb(+[](GtkEventControllerKey *, guint key, guint, GdkModifierType mods, gpointer ud) -> gboolean {
            auto *stack = ADW_VIEW_STACK(ud);
            if (mods & (GDK_CONTROL_MASK | GDK_ALT_MASK))
                return FALSE;
            if (key == GDK_KEY_Escape) {
                app().closeNowPlaying();
                return TRUE;
            }
            int dir = 0;
            if (key == GDK_KEY_Page_Down || key == GDK_KEY_Right)
                dir = 1;
            else if (key == GDK_KEY_Page_Up || key == GDK_KEY_Left)
                dir = -1;
            else if (key == GDK_KEY_Home)
                dir = -1000;
            else if (key == GDK_KEY_End)
                dir = 1000;
            if (!dir)
                return FALSE;
            GtkWidget *focus = gtk_root_get_focus(gtk_widget_get_root(GTK_WIDGET(stack)));
            if (focus && (GTK_IS_EDITABLE(focus) || GTK_IS_RANGE(focus) || GTK_IS_TEXT(focus)))
                return FALSE;
            std::vector<std::string> names;
            GListModel *pages = G_LIST_MODEL(adw_view_stack_get_pages(stack));
            for (guint i = 0; i < g_list_model_get_n_items(pages); ++i) {
                auto *pg = ADW_VIEW_STACK_PAGE(g_list_model_get_item(pages, i));
                if (adw_view_stack_page_get_visible(pg))
                    names.push_back(adw_view_stack_page_get_name(pg));
                g_object_unref(pg);
            }
            g_object_unref(pages);
            const char *cur = adw_view_stack_get_visible_child_name(stack);
            int at = 0;
            for (size_t i = 0; i < names.size(); ++i)
                if (cur && names[i] == cur)
                    at = int(i);
            const int to = std::clamp(at + dir, 0, int(names.size()) - 1);
            if (!names.empty())
                adw_view_stack_set_visible_child_name(stack, names[size_t(to)].c_str());
            return TRUE;
        }), m_details);
        gtk_widget_add_controller(m_sheet, keys);
    }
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
    JsonArray *outs = jarr(m_app.store.currentZone(), "outputs");
    for (guint i = 0; i < jlen(outs); ++i) {
        JsonObject *o = jat(outs, i);
        if (!jbool(o, "hasVolume") && jstr(o, "controlType") != "Incremental")
            continue;
        const double soft = jnum(o, "softLimit", jnum(o, "hardMax", 100));
        const bool toSoft = dir > 0 && soft < jnum(o, "hardMax", 100) && jnum(o, "volume") < soft;
        m_app.store.call("volumeStep", J{{"output", jstr(o, "id")}, {"dir", dir > 0 ? "up" : "down"}, {"limit", toSoft ? "softlimit" : "hardlimit"}});
    }
    showVolumeOsd(dir > 0 ? "up" : "down");
}

void Player::popupZones() { gtk_menu_button_popup(GTK_MENU_BUTTON(m_zoneBtn)); }
void Player::popupVolume() { gtk_menu_button_popup(GTK_MENU_BUTTON(m_volBtn)); }

void Player::toggleMute()
{
    if (JsonObject *o = m_app.store.currentOutput()) {
        m_app.store.call("mute", J{{"output", jstr(o, "id")}});
        showVolumeOsd("mute");
    }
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
    } names[] = {{"Nowplaying", "Album art"}, {"Disc", "Disc art"}, {"Lyrics", "Lyrics"}, {"Composition", "Composition description"},
                 {"Review", "Album review"}, {"Bio", "Artist bio"}, {"Credits", "Track credits"}, {"Clean", "Artist photo"}};
    for (const auto &n : names)
        if (type == n.type)
            return n.name;
    return nullptr;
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
    sui::switchRow(fmt, "Album art: Cycle through gallery", "Steps the cover through the album's images.", [] { return S().pref("nowPlayingRotateArt", false); },
                   [](bool on) { S().setSetting("prefs.nowPlayingRotateArt", Jv(on)); }, {"prefs"});
    sui::presentOver(dlg);
}

} // namespace loom::gtk
