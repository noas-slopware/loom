// The music control of Year On Record: loomd plays one of the year's tracks behind the story (prop yearOnRecordSound {state, volume, muted}),
// this shows mute, a volume slider that opens to the left, and play / pause as four small bars.
#include "yearonrecord_story.h"

#include "app.h"
#include "spacing.h"
#include "widgets.h"

#include <adwaita.h>

#include <algorithm>
#include <cmath>

namespace loom::gtk::yor {

namespace {

Store &S() { return app().store; }
void send(const J &args) { S().call("yearOnRecordSoundtrack", args); }

struct Sound {
    GtkWidget *root = nullptr, *mute = nullptr, *reveal = nullptr, *scale = nullptr, *play = nullptr, *bars = nullptr;
    std::string state;
    bool muted = false, last = false, sharing = false, hover = false, held = false, wants = false, setting = false;
    guint timer = 0, tick = 0, step = 0;

    ~Sound()
    {
        if (timer)
            g_source_remove(timer);
    }

    // The bars move six times a second, and only while there is something to see: playing, on screen, animations on.
    void animate()
    {
        gboolean on = TRUE;
        g_object_get(gtk_settings_get_default(), "gtk-enable-animations", &on, nullptr);
        const bool run = on && state == "playing" && gtk_widget_get_mapped(bars) && !gtk_window_is_suspended(GTK_WINDOW(app().win));
        if (run && !timer)
            timer = g_timeout_add(166, +[](gpointer p) -> gboolean {
                auto *s = static_cast<Sound *>(p);
                ++s->step;
                gtk_widget_queue_draw(s->bars);
                return G_SOURCE_CONTINUE;
            }, this);
        else if (!run && timer) {
            g_source_remove(timer);
            timer = 0;
            gtk_widget_queue_draw(bars);
        }
    }

    void open()   // the slider: under the pointer, for the keyboard, after a long press until the focus goes elsewhere
    {
        GtkWidget *f = gtk_window_get_focus(GTK_WINDOW(app().win));
        const bool inside = f && gtk_widget_is_ancestor(f, root);
        if (!inside && !wants)
            held = false;
        // on a phone it takes what Close and the window's buttons leave
        gtk_widget_set_size_request(scale, std::clamp(gtk_widget_get_width(GTK_WIDGET(app().win)) - 332, 28, 120), -1);
        gtk_revealer_set_reveal_child(GTK_REVEALER(reveal), hover || held || (inside && gtk_window_get_focus_visible(GTK_WINDOW(app().win))));
    }

    void longPress()   // the slider takes the focus once it is there: it stays open until the focus goes elsewhere
    {
        held = true;
        if (gtk_widget_get_mapped(scale)) {
            gtk_widget_grab_focus(scale);
            return;
        }
        wants = true;
        open();
    }

    void share()   // the closing page: loomd fades the music out there and brings it back after
    {
        if (state.empty() || last == sharing)
            return;
        sharing = last;
        send(J{{"sharing", sharing}});
    }

    static void name(GtkWidget *b, const char *text)
    {
        gtk_widget_set_tooltip_text(b, text);
        gtk_accessible_update_property(GTK_ACCESSIBLE(b), GTK_ACCESSIBLE_PROPERTY_LABEL, text, -1);
    }

    void update()
    {
        JsonObject *o = S().propObj("yearOnRecordSound");
        state = jstr(o, "state");
        muted = jbool(o, "muted");
        const double v = jnum(o, "volume");
        gtk_widget_set_visible(root, !state.empty());
        if (state.empty())
            sharing = false;
        gtk_button_set_icon_name(GTK_BUTTON(mute), muted ? "audio-volume-muted-symbolic" : v < 0.34 ? "audio-volume-low-symbolic" : v < 0.67 ? "audio-volume-medium-symbolic" : "audio-volume-high-symbolic");
        name(mute, muted ? "Unmute music" : "Mute music");
        name(play, state == "playing" ? "Pause music" : "Play music");
        if (!tick && !(gtk_widget_get_state_flags(scale) & GTK_STATE_FLAG_ACTIVE)) {   // not under the finger
            setting = true;
            gtk_range_set_value(GTK_RANGE(scale), v);
            setting = false;
        }
        gtk_widget_queue_draw(bars);
        animate();
        share();
    }
};

Sound *of(GtkWidget *control) { return static_cast<Sound *>(g_object_get_data(G_OBJECT(control), "sound")); }

} // namespace

void soundStart() { send(J{{"action", "start"}}); }

void soundClosing(GtkWidget *control, bool last)
{
    of(control)->last = last;
    of(control)->share();
}

bool soundToggle(GtkWidget *control)
{
    Sound *s = of(control);
    if (s->state.empty())
        return false;
    send(J{{"action", s->state == "playing" ? "pause" : "resume"}});
    return true;
}

GtkWidget *soundControl()
{
    auto *s = new Sound;
    GtkWidget *root = s->root = hbox(0);
    g_object_set_data_full(G_OBJECT(root), "sound", s, +[](gpointer p) { delete static_cast<Sound *>(p); });
    gtk_widget_add_css_class(root, "yor-sound");
    gtk_widget_set_name(root, "yor-sound");
    gtk_widget_set_valign(root, GTK_ALIGN_CENTER);

    s->scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 1, 0.05);
    gtk_scale_set_draw_value(GTK_SCALE(s->scale), FALSE);
    gtk_range_set_increments(GTK_RANGE(s->scale), 0.05, 0.1);
    gtk_range_set_round_digits(GTK_RANGE(s->scale), 2);
    gtk_widget_set_name(s->scale, "yor-sound-volume");
    gtk_widget_set_tooltip_text(s->scale, "Music volume");
    gtk_accessible_update_property(GTK_ACCESSIBLE(s->scale), GTK_ACCESSIBLE_PROPERTY_LABEL, "Music volume", -1);
    on(s->scale, "value-changed", [s] {
        if (s->setting || s->tick)
            return;
        s->tick = gtk_widget_add_tick_callback(s->scale, +[](GtkWidget *w, GdkFrameClock *, gpointer u) -> gboolean {   // one call a frame at most
            static_cast<Sound *>(u)->tick = 0;
            send(J{{"volume", gtk_range_get_value(GTK_RANGE(w))}});
            return G_SOURCE_REMOVE;
        }, s, nullptr);
    });
    g_signal_connect_after(s->scale, "map", cb(+[](GtkWidget *w, gpointer u) {
        auto *s = static_cast<Sound *>(u);
        if (s->wants) {
            gtk_widget_grab_focus(w);
            s->wants = false;
        }
    }), s);
    s->reveal = gtk_revealer_new();
    gtk_revealer_set_transition_type(GTK_REVEALER(s->reveal), GTK_REVEALER_TRANSITION_TYPE_SLIDE_LEFT);
    gtk_revealer_set_transition_duration(GTK_REVEALER(s->reveal), 180);
    gtk_revealer_set_child(GTK_REVEALER(s->reveal), s->scale);
    gtk_box_append(GTK_BOX(root), s->reveal);

    s->mute = gtk_button_new_from_icon_name("audio-volume-high-symbolic");
    gtk_widget_set_name(s->mute, "yor-sound-mute");
    onClick(s->mute, [s] { send(J{{"muted", !s->muted}}); });
    GtkGesture *press = gtk_gesture_long_press_new();
    gtk_gesture_single_set_touch_only(GTK_GESTURE_SINGLE(press), TRUE);
    gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(press), GTK_PHASE_CAPTURE);
    g_signal_connect(press, "pressed", cb(+[](GtkGestureLongPress *g, double, double, gpointer u) {
        auto *s = static_cast<Sound *>(u);
        gtk_gesture_set_state(GTK_GESTURE(g), GTK_EVENT_SEQUENCE_CLAIMED);   // not a tap: it does not mute as well
        s->longPress();
    }), s);
    gtk_widget_add_controller(s->mute, GTK_EVENT_CONTROLLER(press));
    gtk_box_append(GTK_BOX(root), s->mute);

    s->bars = gtk_drawing_area_new();
    gtk_widget_set_size_request(s->bars, 16, 16);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(s->bars), +[](GtkDrawingArea *a, cairo_t *cr, int w, int h, gpointer u) {
        auto *s = static_cast<Sound *>(u);
        GdkRGBA c;
        gtk_widget_get_color(GTK_WIDGET(a), &c);
        gdk_cairo_set_source_rgba(cr, &c);
        const double bw = 2.5, gap = (w - 4 * bw) / 3;
        for (int i = 0; i < 4; ++i) {
            static const double rest[] = {0.45, 0.8, 0.6, 0.35}, speed[] = {1.9, 2.7, 2.3, 3.1};
            const double k = s->state != "playing" ? 0.22 : s->timer ? 0.3 + 0.7 * std::fabs(std::sin(s->step * speed[i] * 0.31 + i * 1.7)) : rest[i];
            const double bh = std::max(bw, std::round(h * k)), x = i * (bw + gap), r = bw / 2;
            cairo_new_sub_path(cr);
            cairo_arc(cr, x + r, h - bh + r, r, G_PI, 2 * G_PI);
            cairo_arc(cr, x + r, h - r, r, 0, G_PI);
            cairo_close_path(cr);
        }
        cairo_fill(cr);
    }, s, nullptr);
    gtk_widget_set_halign(s->bars, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(s->bars, GTK_ALIGN_CENTER);
    s->play = gtk_button_new();
    gtk_button_set_child(GTK_BUTTON(s->play), s->bars);
    gtk_widget_set_name(s->play, "yor-sound-play");
    onClick(s->play, [root] { soundToggle(root); });
    gtk_box_append(GTK_BOX(root), s->play);

    GtkEventController *motion = gtk_event_controller_motion_new();
    on(motion, "notify::contains-pointer", [s, motion] {
        s->hover = gtk_event_controller_motion_contains_pointer(GTK_EVENT_CONTROLLER_MOTION(motion));
        s->open();
    });
    gtk_widget_add_controller(root, motion);
    for (const char *sig : {"notify::focus-widget", "notify::focus-visible"})
        g_signal_connect_object(app().win, sig, cb(+[](GObject *, GParamSpec *, GtkWidget *w) {
            if (gtk_widget_get_root(w))
                of(w)->open();
        }), root, G_CONNECT_DEFAULT);
    g_signal_connect_object(app().win, "notify::suspended", cb(+[](GObject *, GParamSpec *, GtkWidget *w) { of(w)->animate(); }), root, G_CONNECT_DEFAULT);
    g_signal_connect_object(gtk_settings_get_default(), "notify::gtk-enable-animations", cb(+[](GObject *, GParamSpec *, GtkWidget *w) { of(w)->animate(); }), root, G_CONNECT_DEFAULT);
    for (const char *sig : {"map", "unmap"})
        g_signal_connect_after(s->bars, sig, cb(+[](GtkWidget *, gpointer u) { static_cast<Sound *>(u)->animate(); }), s);
    setStepAction(root, [s](const std::string &how) {   // act:yor-sound=hover | leave | longpress | <volume>
        if (how == "longpress") {
            s->longPress();
            return;
        }
        if (g_ascii_isdigit(how[0])) {   // 0.7: a quick drag there, several steps in one frame
            for (int i = 1; i <= 5; ++i)
                gtk_range_set_value(GTK_RANGE(s->scale), g_ascii_strtod(how.c_str(), nullptr) * i / 5);
            return;
        }
        s->hover = how == "hover";
        s->open();
    });
    S().watch(root, "yearOnRecordSound", [s] { s->update(); });
    return root;
}

} // namespace loom::gtk::yor
