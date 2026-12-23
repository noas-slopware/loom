#include "yearonrecord_story.h"

#include "app.h"
#include "json.h"
#include "pages/pages.h"
#include "spacing.h"
#include "widgets.h"

#include <adwaita.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace loom::gtk {

using namespace yor;

namespace {

Store &S() { return app().store; }

GtkStack *g_host = nullptr;
GtkWidget *g_focus = nullptr;   // what had the focus before the story (weak)

// Loaded after a theme's own sheet and at its priority (see style.cpp's kLayoutCss): the story looks the same under every theme.
constexpr const char *kCss = R"css(
.yor-story { color: var(--yor-ink); background-color: var(--yor-bg); background-image: radial-gradient(circle farthest-side at 88% 0%, var(--yor-glow), transparent 100%);
             transition: background-color 420ms ease-out; }
.yor-story headerbar { background: none; box-shadow: none; border: none; color: inherit; min-height: 46px; }
.yor-story label { color: inherit; }
.yor-story .yor-dim { color: var(--yor-dim); }
.yor-story .yor-accent { color: var(--yor-accent); }
.yor-story scrolledwindow, .yor-story viewport { background: none; border: none; box-shadow: none; }
.yor-story undershoot, .yor-story overshoot { background: none; box-shadow: none; }
.yor-story .cover { background-color: var(--yor-soft); box-shadow: 0 2px 10px alpha(black, 0.14); }
.yor-story .cover.yor-quarter { border-radius: 0; box-shadow: none; }
.yor-story .cover.yor-unplayed { opacity: 0.32; box-shadow: none; }
.yor-story .cover.yor-lead { outline: 3px solid var(--yor-accent); outline-offset: 1px; }
.yor-story .yor-round { border-radius: 10px; }
.yor-story .yor-tile { background-color: var(--yor-soft); color: var(--yor-accent); border-radius: 10px; }
.yor-story .yor-round .yor-tile { background-color: transparent; }
.yor-story .yor-chip { background-color: var(--yor-soft); border-radius: 16px; padding: 5px 14px; }
.yor-story button.yor-pill { background-image: none; background-color: var(--yor-soft); color: var(--yor-ink); border: none; box-shadow: none; border-radius: 9999px; padding: 9px 22px; min-height: 24px; }
.yor-story button.yor-pill:hover { background-color: color-mix(in srgb, var(--yor-soft) 86%, var(--yor-accent)); }
.yor-story button.yor-pill.filled { background-color: var(--yor-accent); color: var(--yor-on-accent); }
.yor-story button.yor-pill.filled:hover { background-color: color-mix(in srgb, var(--yor-accent) 88%, var(--yor-ink)); }
.yor-story button.yor-pill label { font-weight: 700; }
.yor-story button.yor-pill:disabled { opacity: 0.62; }
.yor-story button.yor-pill:focus-visible, .yor-story button.yor-row:focus-visible { outline: 2px solid var(--yor-accent); outline-offset: 2px; }
.yor-story button.yor-row { background-image: none; background-color: color-mix(in srgb, var(--yor-bg) 60%, var(--yor-soft)); color: var(--yor-ink); border: none; box-shadow: none; border-radius: 12px; padding: 8px 16px; min-height: 40px; }
.yor-story button.yor-row:hover { background-color: var(--yor-soft); }
.yor-story .yor-sound { background-color: var(--yor-soft); color: var(--yor-ink); border-radius: 9999px; padding: 0 3px; }
.yor-story .yor-sound button { background: none; border: none; box-shadow: none; outline: none; color: var(--yor-ink); border-radius: 9999px; padding: 0; margin: 3px 0; min-width: 32px; min-height: 30px; }
.yor-story .yor-sound button:hover { background-color: color-mix(in srgb, var(--yor-soft) 80%, var(--yor-accent)); }
.yor-story .yor-sound button:focus-visible { outline: 2px solid var(--yor-accent); outline-offset: -2px; }
.yor-story .yor-sound scale { margin: 0; padding: 6px 4px 6px 14px; min-height: 0; }
.yor-story .yor-sound scale > trough { background: color-mix(in srgb, var(--yor-soft) 70%, var(--yor-accent)); border: none; box-shadow: none; min-height: 4px; border-radius: 9999px; outline: none; }
.yor-story .yor-sound scale > trough > highlight { background: var(--yor-accent); border: none; box-shadow: none; border-radius: 9999px; min-height: 4px; margin: 0; }
.yor-story .yor-sound scale > trough > slider { background: var(--yor-accent); border: none; box-shadow: none; min-width: 14px; min-height: 14px; margin: -5px; border-radius: 9999px; }
.yor-story .yor-sound scale:focus-visible > trough > slider { box-shadow: 0 0 0 3px alpha(var(--yor-accent), 0.35); }
.yor-card-frame { border-radius: 14px; box-shadow: 0 1px 6px alpha(black, 0.22); }
)css";

struct Page {
    Palette pal;
    GtkWidget *slot = nullptr;    // the carousel's page
    bool built = false, seeded = false;
    std::vector<std::pair<GtkWidget *, std::string>> rich;
    std::vector<GtkWidget *> drawn;
    std::vector<std::function<void()>> sync;
};

struct Story {
    GtkWidget *root = nullptr, *body = nullptr, *carousel = nullptr, *segments = nullptr, *bottom = nullptr, *back = nullptr, *next = nullptr, *count = nullptr, *status = nullptr, *sound = nullptr;
    GtkCssProvider *css = nullptr;
    JsonNode *pages = nullptr;           // our own copy: the prop is replaced under us
    std::vector<JsonObject *> shown;     // the kinds Loom knows, in the Core's order
    std::vector<std::unique_ptr<Page>> page;   // one per shown page, and the closing one
    std::string sig, state;
    int year = 0, at = 0, w = 0, h = 0, builtW = 0, builtH = 0;
    bool all = false;                    // "View all N cards"
    guint resize = 0;
    Rgb accent{0.21, 0.52, 0.89};
    bool dark = false, soundAsked = false;

    ~Story()
    {
        if (resize)
            g_source_remove(resize);
        if (css) {
            gtk_style_context_remove_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(css));
            g_object_unref(css);
        }
        if (pages)
            json_node_unref(pages);
    }

    int count_() const { return int(shown.size()) + 1; }
    bool narrow() const { return w < 820; }

    void readTheme()
    {
        GdkRGBA c;
        G_GNUC_BEGIN_IGNORE_DEPRECATIONS   // a theme's named colours (Orchis' accent is not libadwaita's)
        GtkStyleContext *sc = gtk_widget_get_style_context(GTK_WIDGET(app().win));
        if (gtk_style_context_lookup_color(sc, "accent_bg_color", &c))
            accent = {c.red, c.green, c.blue};
        dark = adw_style_manager_get_dark(adw_style_manager_get_default());
        if (gtk_style_context_lookup_color(sc, "window_fg_color", &c))
            dark = (c.red + c.green + c.blue) / 3 > 0.5;
        G_GNUC_END_IGNORE_DEPRECATIONS
    }

    void writeCss()
    {
        std::string s;
        auto rule = [&](const std::string &sel, const Palette &p) {
            s += sel + " { --yor-bg: " + p.bg.hex() + "; --yor-glow: " + p.glow.hex() + "; --yor-ink: " + p.ink.hex() + "; --yor-dim: " + p.dim.hex() + "; --yor-accent: " +
                 p.accent.hex() + "; --yor-on-accent: " + p.onAccent.hex() + "; --yor-soft: " + p.soft.hex() + "; }\n";
        };
        rule(".yor-story", page.empty() ? palette(accent, dark) : page[size_t(at)]->pal);
        for (size_t i = 0; i < page.size(); ++i)
            if (page[i]->built)
                rule(".yor-story .yor-p" + std::to_string(i) + " { color: " + page[i]->pal.ink.hex() + "; }\n.yor-story .yor-p" + std::to_string(i), page[i]->pal);
        gtk_css_provider_load_from_string(css, s.c_str());
    }

    void paint(Page &p)   // the page's texts and figures in its colours
    {
        const std::string hex = p.pal.accent.hex();
        for (const auto &[l, text] : p.rich) {
            std::string m = text;
            for (size_t i = 0; (i = m.find("@accent@", i)) != std::string::npos;)
                m.replace(i, 8, hex);
            gtk_label_set_markup(GTK_LABEL(l), m.c_str());
        }
        for (GtkWidget *d : p.drawn)
            gtk_widget_queue_draw(d);
    }

    // The colour of a page: its lead cover's, else the theme's accent.
    void seed(size_t i, std::function<void()> then)
    {
        Page &p = *page[i];
        if (p.seeded || i >= shown.size()) {
            then();
            return;
        }
        const std::vector<std::string> pics = pictures(shown[i]);
        if (pics.empty()) {
            p.seeded = true;
            then();
            return;
        }
        app().art.load(pics.front(), 300, "1by1", G_OBJECT(p.slot), [this, &p, then](GdkTexture *t) {
            Rgb c;
            p.seeded = true;
            if (seedOf(t, &c))
                p.pal = palette(c, dark);
            then();
        }, [&p, then] {
            p.seeded = true;
            then();
        });
    }

    GtkWidget *closingPage(double W);
    void build(int i);
    void buildNear();
    void rebuildAll();
    void show(int i, bool animate = true);
    void moved(int i);
    void setPages(JsonObject *prop);
    void message(JsonObject *prop);
    void update();
    void scrollPage(int dir, bool whole);
    bool key(guint val, GdkModifierType mods);
    void restyle();
};

Story *g_story = nullptr;

bool touchOnly()
{
    GdkSeat *seat = gdk_display_get_default_seat(gdk_display_get_default());
    const GdkSeatCapabilities c = seat ? gdk_seat_get_capabilities(seat) : GDK_SEAT_CAPABILITY_NONE;
    return windowCollapsed() || ((c & GDK_SEAT_CAPABILITY_TOUCH) && !(c & GDK_SEAT_CAPABILITY_POINTER));
}

GtkWidget *Story::closingPage(double W)
{
    const bool phone = narrow();
    GtkWidget *b = vbox(0);
    W = std::min(W, 680.0);
    gtk_widget_set_size_request(b, int(W), -1);
    gtk_box_append(GTK_BOX(b), bigText("Thanks for listening.", W, 2, phone ? 42 : 64, 26, 900));
    GtkWidget *love = para("Now share the love.", phone ? 21 : 27, 800, "yor-accent");
    gtk_widget_set_margin_top(love, sp::xs);
    gtk_box_append(GTK_BOX(b), love);
    GtkWidget *how = para(touchOnly() ? "Tap any card to share." : "Click any card to share.", phone ? 16 : 18, 500, "yor-dim");
    gtk_widget_set_margin_top(how, sp::xs);
    gtk_box_append(GTK_BOX(b), how);
    GtkWidget *list = vbox(sp::s);
    gtk_widget_set_margin_top(list, sp::xl);
    const size_t n = shown.size(), rows = all || n <= 7 ? n : 6;   // "View all 7 cards" for one more row would be silly
    for (size_t i = 0; i < rows; ++i) {
        const std::string eyebrow = jstr(shown[i], "eyebrow"), fact = jstr(shown[i], "fact");
        GtkWidget *row = gtk_button_new(), *line = hbox(sp::m);
        gtk_widget_add_css_class(row, "yor-row");
        gtk_widget_set_name(row, ("yor-card-" + std::to_string(i + 1)).c_str());
        GtkWidget *num = para(std::to_string(i + 1), 16, 800, "yor-accent");
        gtk_widget_set_hexpand(num, FALSE);
        gtk_widget_set_size_request(num, 24, -1);
        gtk_box_append(GTK_BOX(line), num);
        GtkWidget *t = vbox(0);
        gtk_widget_set_hexpand(t, TRUE);
        gtk_widget_set_valign(t, GTK_ALIGN_CENTER);
        if (!eyebrow.empty())
            gtk_box_append(GTK_BOX(t), para(eyebrow, 14, 600, "yor-dim"));
        if (!fact.empty())
            gtk_box_append(GTK_BOX(t), para(fact, 17, 700));
        gtk_box_append(GTK_BOX(line), t);
        GtkWidget *share = label("Share ›", {"yor-accent"});
        gtk_box_append(GTK_BOX(line), share);
        gtk_button_set_child(GTK_BUTTON(row), line);
        gtk_accessible_update_property(GTK_ACCESSIBLE(row), GTK_ACCESSIBLE_PROPERTY_LABEL, ("Share " + eyebrow + ", " + fact).c_str(), -1);
        onClick(row, [this, i] { seed(i, [this, i] { openCard(shown[i], year, page[i]->pal); }); });
        gtk_box_append(GTK_BOX(list), row);
    }
    if (rows < n) {
        GtkWidget *more = pillButton("View all " + std::to_string(n) + " cards", nullptr, "yor-view-all", false, [this] {
            all = true;
            g_idle_add_once(+[](gpointer) {   // the button that was clicked goes with the page
                if (!g_story)
                    return;
                g_story->page.back()->built = false;
                g_story->build(int(g_story->shown.size()));
                g_story->writeCss();
            }, nullptr);
        });
        gtk_widget_set_halign(more, GTK_ALIGN_CENTER);
        gtk_widget_set_margin_top(more, sp::s);
        gtk_box_append(GTK_BOX(list), more);
    }
    gtk_box_append(GTK_BOX(b), list);
    return b;
}

void Story::build(int i)
{
    if (i < 0 || i >= count_() || w <= 0 || page[size_t(i)]->built)
        return;
    Page &p = *page[size_t(i)];
    p.built = true;
    p.rich.clear();
    p.drawn.clear();
    p.sync.clear();
    const int side = narrow() ? sp::l : 48;
    const double W = std::min(1080, w - 2 * side), H = h - 2 * sp::m;
    GtkWidget *content = nullptr;
    if (size_t(i) == shown.size()) {
        content = closingPage(W);
    } else {
        Ctx c;
        c.page = shown[size_t(i)];
        c.W = W;
        c.H = H;
        c.narrow = narrow();
        c.year = year;
        c.pal = &p.pal;
        c.rich = &p.rich;
        c.drawn = &p.drawn;
        c.sync = &p.sync;
        content = buildPage(c);
    }
    // Centred by a clamp: a widget aligned to the centre is asked for its width at the height it gets, and a page of wrapping texts then
    // takes the whole window.
    GtkWidget *room = adw_clamp_new();
    adw_clamp_set_maximum_size(ADW_CLAMP(room), int(size_t(i) == shown.size() ? std::min(W, 680.0) : W));
    adw_clamp_set_tightening_threshold(ADW_CLAMP(room), adw_clamp_get_maximum_size(ADW_CLAMP(room)));
    gtk_widget_set_halign(content, GTK_ALIGN_FILL);
    adw_clamp_set_child(ADW_CLAMP(room), content);
    content = room;
    gtk_widget_set_valign(content, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_top(content, sp::m);
    gtk_widget_set_margin_bottom(content, sp::m);
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_EXTERNAL, GTK_POLICY_AUTOMATIC);   // the window may get narrower than the page: it is built again then
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), content);
    gtk_widget_set_vexpand(sw, TRUE);
    gtk_widget_set_hexpand(sw, TRUE);
    adw_bin_set_child(ADW_BIN(p.slot), sw);
    paint(p);
    for (const auto &fn : p.sync)
        fn();
    seed(size_t(i), [this, &p] {
        paint(p);
        writeCss();
    });
}

void Story::buildNear()
{
    for (int d : {0, 1, -1})
        build(at + d);
    writeCss();
}

void Story::rebuildAll()
{
    builtW = w;
    builtH = h;
    for (auto &p : page)
        p->built = false;
    for (size_t i = 0; i < page.size(); ++i)
        if (std::abs(int(i) - at) > 1)
            adw_bin_set_child(ADW_BIN(page[i]->slot), nullptr);
    buildNear();
}

void Story::moved(int i)
{
    at = i;
    buildNear();
    gtk_widget_queue_draw(segments);
    const int n = count_();
    gtk_label_set_text(GTK_LABEL(count), (std::to_string(i + 1) + " / " + std::to_string(n)).c_str());
    gtk_widget_set_opacity(back, i > 0);
    gtk_widget_set_sensitive(back, i > 0);
    setPill(next, i == 0 ? "See your year" : i == n - 1 ? "Done" : "Continue", nullptr);
    for (int k = 0; k < n; ++k)   // Tab stays on the page in front
        gtk_widget_set_can_focus(page[size_t(k)]->slot, k == i);
    soundClosing(sound, i == n - 1);
    const std::string says = i < int(shown.size()) ? jstr(shown[size_t(i)], "eyebrow") + ". " + jstr(shown[size_t(i)], "fact") : "Thanks for listening. Now share the love.";
    gtk_accessible_announce(GTK_ACCESSIBLE(root), says.c_str(), GTK_ACCESSIBLE_ANNOUNCEMENT_PRIORITY_MEDIUM);
}

void Story::show(int i, bool animate)
{
    if (i < 0 || i >= count_() || !carousel)
        return;
    build(i);
    gboolean on = TRUE;
    g_object_get(gtk_settings_get_default(), "gtk-enable-animations", &on, nullptr);
    adw_carousel_scroll_to(ADW_CAROUSEL(carousel), page[size_t(i)]->slot, animate && on);
    if (i != at)
        moved(i);
}

void Story::setPages(JsonObject *prop)
{
    JsonNode *arr = jmember(prop, "pages");
    const std::string now = jsonText(arr) + jstr(prop, "year");
    if (now == sig) {   // only a button's state changed
        for (auto &p : page)
            if (p->built)
                for (const auto &fn : p->sync)
                    fn();
        return;
    }
    const int was = sig.empty() ? 0 : at;
    sig = now;
    while (GtkWidget *c = gtk_widget_get_first_child(body))
        gtk_box_remove(GTK_BOX(body), c);
    carousel = status = nullptr;
    page.clear();
    shown.clear();
    if (pages)
        json_node_unref(pages);
    pages = json_node_copy(arr);
    year = int(jint(prop, "year"));
    JsonArray *a = jarr(pages);
    for (guint i = 0; i < jlen(a); ++i)
        if (JsonObject *o = jat(a, i); o && knownKind(jstr(o, "kind")))
            shown.push_back(o);

    carousel = adw_carousel_new();
    gtk_widget_set_name(carousel, "yor-carousel");
    adw_carousel_set_allow_scroll_wheel(ADW_CAROUSEL(carousel), FALSE);
    adw_carousel_set_spacing(ADW_CAROUSEL(carousel), 0);
    gtk_widget_set_vexpand(carousel, TRUE);
    gtk_widget_set_hexpand(carousel, TRUE);
    for (int i = 0; i < count_(); ++i) {
        auto p = std::make_unique<Page>();
        p->pal = palette(accent, dark);
        p->slot = adw_bin_new();
        gtk_widget_set_hexpand(p->slot, TRUE);
        gtk_widget_add_css_class(p->slot, ("yor-p" + std::to_string(i)).c_str());
        adw_carousel_append(ADW_CAROUSEL(carousel), p->slot);
        page.push_back(std::move(p));
    }
    g_signal_connect(carousel, "page-changed", cb(+[](AdwCarousel *, guint i, gpointer u) {
        auto *s = static_cast<Story *>(u);
        if (int(i) != s->at && adw_carousel_get_position(ADW_CAROUSEL(s->carousel)) == double(i))   // a swipe; Back and Continue have moved already
            s->moved(int(i));
    }), this);
    gtk_box_append(GTK_BOX(body), carousel);
    gtk_widget_set_visible(bottom, TRUE);
    gtk_widget_set_visible(segments, TRUE);
    at = std::min(was, count_() - 1);
    builtW = w;
    builtH = h;
    moved(at);
    if (at)
        show(at, false);
    gtk_widget_grab_focus(next);
}

// loading, pending, none and error
void Story::message(JsonObject *prop)
{
    while (GtkWidget *c = gtk_widget_get_first_child(body))
        gtk_box_remove(GTK_BOX(body), c);
    carousel = nullptr;
    page.clear();
    shown.clear();
    sig.clear();
    at = 0;
    gtk_widget_set_visible(bottom, FALSE);
    gtk_widget_set_visible(segments, FALSE);
    const bool loading = state == "loading";
    status = vbox(sp::s);
    gtk_widget_set_name(status, "yor-status");
    gtk_widget_set_vexpand(status, TRUE);
    gtk_widget_set_hexpand(status, TRUE);
    gtk_widget_set_valign(status, GTK_ALIGN_CENTER);
    setMargins(status, 0, sp::xl, 72, sp::xl);
    GtkWidget *icon = loading ? adw_spinner_new() : gtk_image_new_from_icon_name("loom-gift-symbolic");
    if (loading) {
        gtk_widget_set_size_request(icon, 64, 64);
    } else {
        gtk_image_set_pixel_size(GTK_IMAGE(icon), 96);
    }
    gtk_widget_add_css_class(icon, "yor-accent");
    gtk_widget_set_halign(icon, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(status), icon);
    auto line = [this](const std::string &text, double px, int weight, const char *cls, int top) {
        if (text.empty())
            return;
        GtkWidget *l = para(text, px, weight, cls, 0.5f), *clamp = adw_clamp_new();
        adw_clamp_set_maximum_size(ADW_CLAMP(clamp), 620);
        adw_clamp_set_child(ADW_CLAMP(clamp), l);
        gtk_widget_set_margin_top(clamp, top);
        gtk_box_append(GTK_BOX(status), clamp);
    };
    std::string title = jstr(prop, "title");
    line(title.empty() && loading ? "Getting your year ready." : title, narrow() ? 28 : 40, 800, nullptr, sp::l);
    line(jstr(prop, "text"), narrow() ? 17 : 19, 500, "yor-dim", 0);
    GtkWidget *focus = nullptr;
    if (jbool(prop, "canRetry")) {
        focus = pillButton("Try again", "view-refresh-symbolic", "yor-retry", true, [] { S().call("yearOnRecordOpen"); });
        gtk_widget_set_halign(focus, GTK_ALIGN_CENTER);
        gtk_widget_set_margin_top(focus, sp::l);
        gtk_box_append(GTK_BOX(status), focus);
    }
    gtk_box_append(GTK_BOX(body), status);
    writeCss();
    gtk_widget_grab_focus(focus ? focus : root);
    gtk_accessible_announce(GTK_ACCESSIBLE(root), (loading ? "Getting your year ready." : title).c_str(), GTK_ACCESSIBLE_ANNOUNCEMENT_PRIORITY_MEDIUM);
}

void Story::update()
{
    JsonObject *prop = S().propObj("yearOnRecord");
    const std::string st = jstr(prop, "status");
    if (st.empty() && !state.empty())   // the daemon went away: what is on screen stays
        return;
    if (st == "ok" && jlen(jarr(prop, "pages"))) {
        state = st;
        setPages(prop);
        if (!soundAsked && app().shot.out.empty()) {   // a screenshot run stays silent (hook yor-sound asks the mock)
            soundAsked = true;
            soundStart();
        }
        return;
    }
    const std::string now = st.empty() ? "loading" : st, all_ = now + jstr(prop, "title") + jstr(prop, "text");
    if (now == "loading" && state == "ok")   // asked again after a reconnect
        return;
    if (status && g_strcmp0(static_cast<const char *>(g_object_get_data(G_OBJECT(status), "says")), all_.c_str()) == 0)
        return;
    state = now;
    message(prop);
    g_object_set_data_full(G_OBJECT(status), "says", g_strdup(all_.c_str()), g_free);
}

void Story::restyle()
{
    readTheme();
    for (auto &p : page) {
        p->seeded = false;
        p->pal = palette(accent, dark);
    }
    if (page.empty())
        writeCss();
    else
        rebuildAll();
}

void Story::scrollPage(int dir, bool whole)
{
    if (!carousel)
        return;
    if (GtkWidget *sw = adw_bin_get_child(ADW_BIN(page[size_t(at)]->slot))) {
        GtkAdjustment *a = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(sw));
        scrollTo(a, sw, gtk_adjustment_get_value(a) + dir * (whole ? gtk_adjustment_get_page_size(a) * 0.9 : 90), 160);
    }
}

// Keys nothing in the page wanted. The shell under the story must not act on its own ones (search, Back, Now Playing, ...): only
// playback, volume, full screen and closing the window go on.
bool Story::key(guint val, GdkModifierType mods)
{
    const guint m = mods & (GDK_CONTROL_MASK | GDK_ALT_MASK | GDK_SHIFT_MASK | GDK_SUPER_MASK);
    const bool rtl = gtk_widget_get_direction(root) == GTK_TEXT_DIR_RTL;
    if (m == 0) {
        switch (val) {
        case GDK_KEY_Escape: closeYearOnRecord(); return true;
        case GDK_KEY_Right: case GDK_KEY_KP_Right: show(at + (rtl ? -1 : 1)); return true;
        case GDK_KEY_Left: case GDK_KEY_KP_Left: show(at + (rtl ? 1 : -1)); return true;
        case GDK_KEY_Home: show(0); return true;
        case GDK_KEY_End: show(count_() - 1); return true;
        case GDK_KEY_Down: case GDK_KEY_KP_Down: scrollPage(1, false); return true;
        case GDK_KEY_Up: case GDK_KEY_KP_Up: scrollPage(-1, false); return true;
        case GDK_KEY_space: {   // a button takes it itself; from a slider it is nobody's
            GtkWidget *f = gtk_window_get_focus(GTK_WINDOW(app().win));
            return (f && (GTK_IS_RANGE(f) || GTK_IS_EDITABLE(f))) || soundToggle(sound);
        }
        case GDK_KEY_Page_Down: scrollPage(1, true); return true;
        case GDK_KEY_Page_Up: scrollPage(-1, true); return true;
        default: break;
        }
    }
    if (val == GDK_KEY_Tab || val == GDK_KEY_ISO_Left_Tab || val == GDK_KEY_space || val == GDK_KEY_Return || val == GDK_KEY_F11 || val >= 0x1008FF00)   // XF86 media keys
        return false;
    if (m & GDK_CONTROL_MASK)
        switch (gdk_keyval_to_lower(val)) {
        case GDK_KEY_j: case GDK_KEY_k: case GDK_KEY_t: case GDK_KEY_m: case GDK_KEY_Up: case GDK_KEY_Down: case GDK_KEY_q: case GDK_KEY_w: return false;
        default: return true;
        }
    return true;
}

GtkWidget *newStory()
{
    auto *s = new Story;
    s->css = gtk_css_provider_new();
    gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(s->css), GTK_STYLE_PROVIDER_PRIORITY_USER);
    s->readTheme();

    GtkWidget *root = s->root = vbox(0);
    g_object_set_data_full(G_OBJECT(root), "story", s, +[](gpointer p) {
        if (g_story == p)
            g_story = nullptr;
        delete static_cast<Story *>(p);
    });
    gtk_widget_add_css_class(root, "yor-story");
    gtk_widget_set_name(root, "yor-story");
    gtk_widget_set_focusable(root, TRUE);

    GtkWidget *header = adw_header_bar_new();
    adw_header_bar_set_title_widget(ADW_HEADER_BAR(header), adw_window_title_new("", ""));
    GtkWidget *close = pillButton("Close", nullptr, "yor-close", false, [] { closeYearOnRecord(); });
    gtk_widget_set_margin_start(close, sp::s);
    adw_header_bar_pack_start(ADW_HEADER_BAR(header), close);
    s->sound = soundControl();
    adw_header_bar_pack_end(ADW_HEADER_BAR(header), s->sound);
    gtk_box_append(GTK_BOX(root), header);

    s->segments = GTK_WIDGET(g_object_new(GTK_TYPE_DRAWING_AREA, "accessible-role", GTK_ACCESSIBLE_ROLE_PRESENTATION, nullptr));
    gtk_widget_set_size_request(s->segments, -1, 4);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(s->segments), +[](GtkDrawingArea *, cairo_t *cr, int w, int h, gpointer u) {
        auto *s = static_cast<Story *>(u);
        const int n = s->count_();
        if (s->page.empty())
            return;
        const Palette &p = s->page[size_t(s->at)]->pal;
        const double gap = 4, each = (w - (n - 1) * gap) / n;
        for (int i = 0; i < n; ++i) {
            cairo_set_source_rgba(cr, p.accent.r, p.accent.g, p.accent.b, i <= s->at ? 1 : 0.2);
            const double x = i * (each + gap), r = std::min(h / 2.0, each / 2);
            cairo_new_sub_path(cr);
            cairo_arc(cr, x + each - r, r, r, -G_PI_2, G_PI_2);
            cairo_arc(cr, x + r, r, r, G_PI_2, 3 * G_PI_2);
            cairo_close_path(cr);
            cairo_fill(cr);
        }
    }, s, nullptr);
    GtkWidget *segs = adw_clamp_new();
    adw_clamp_set_maximum_size(ADW_CLAMP(segs), 1080);
    adw_clamp_set_tightening_threshold(ADW_CLAMP(segs), 1080);
    adw_clamp_set_child(ADW_CLAMP(segs), s->segments);
    setMargins(segs, sp::s, sp::l, sp::s, sp::l);
    gtk_box_append(GTK_BOX(root), segs);

    // The pages are laid out for the room they get, which an empty drawing area under them tells.
    GtkWidget *ov = gtk_overlay_new(), *room = gtk_drawing_area_new();
    gtk_widget_set_vexpand(ov, TRUE);
    gtk_overlay_set_child(GTK_OVERLAY(ov), room);
    s->body = vbox(0);
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), s->body);
    g_signal_connect(room, "resize", cb(+[](GtkDrawingArea *, int w, int h, gpointer u) {
        auto *s = static_cast<Story *>(u);
        s->w = w;
        s->h = h;
        if (!s->resize)
            s->resize = g_idle_add(+[](gpointer u2) -> gboolean {
                auto *s2 = static_cast<Story *>(u2);
                s2->resize = 0;
                if (s2->carousel && (s2->w != s2->builtW || std::abs(s2->h - s2->builtH) > 24))
                    s2->rebuildAll();
                return G_SOURCE_REMOVE;
            }, s);
    }), s);
    gtk_box_append(GTK_BOX(root), ov);

    GtkWidget *bar = s->bottom = gtk_center_box_new();
    s->back = pillButton("Back", nullptr, "yor-back", false, [s] { s->show(s->at - 1); });
    s->next = pillButton("Continue", nullptr, "yor-next", true, [s] {
        if (s->at + 1 < s->count_())
            s->show(s->at + 1);
        else
            closeYearOnRecord();
    });
    s->count = label("", {"yor-dim", "numeric"}, 0.5f);
    gtk_widget_set_name(s->count, "yor-count");
    gtk_center_box_set_start_widget(GTK_CENTER_BOX(bar), s->back);
    gtk_center_box_set_center_widget(GTK_CENTER_BOX(bar), s->count);
    gtk_center_box_set_end_widget(GTK_CENTER_BOX(bar), s->next);
    GtkWidget *clamp = adw_clamp_new();
    adw_clamp_set_maximum_size(ADW_CLAMP(clamp), 1080);
    adw_clamp_set_tightening_threshold(ADW_CLAMP(clamp), 1080);
    adw_clamp_set_child(ADW_CLAMP(clamp), bar);
    setMargins(clamp, sp::m, sp::l, sp::l, sp::l);
    gtk_box_append(GTK_BOX(root), clamp);

    GtkEventController *k = gtk_event_controller_key_new();
    g_signal_connect(k, "key-pressed", cb(+[](GtkEventControllerKey *, guint val, guint, GdkModifierType mods, gpointer u) -> gboolean {
        return static_cast<Story *>(u)->key(val, mods);
    }), s);
    gtk_widget_add_controller(root, k);
    // Home and End go to the first and the last page: a page that scrolls would take them for itself when the focus is in it.
    GtkEventController *ends = gtk_event_controller_key_new();
    gtk_event_controller_set_propagation_phase(ends, GTK_PHASE_CAPTURE);
    g_signal_connect(ends, "key-pressed", cb(+[](GtkEventControllerKey *, guint val, guint, GdkModifierType mods, gpointer u) -> gboolean {
        return (val == GDK_KEY_Home || val == GDK_KEY_End) && static_cast<Story *>(u)->key(val, mods);
    }), s);
    gtk_widget_add_controller(s->body, ends);
    setStepAction(root, [s](const std::string &name) {   // act:yor-story=Right
        guint val = 0;
        GdkModifierType mods = GdkModifierType(0);
        gtk_accelerator_parse(name.c_str(), &val, &mods);
        g_printerr("yor key %s: %s\n", name.c_str(), s->key(val, mods) ? "taken" : "left alone");
    });

    S().watch(root, "yearOnRecord", [s] { s->update(); }, false);
    S().onEvent(root, "connection", [s](JsonObject *) {
        s->soundAsked = false;   // a new loomd knows of neither
        if (S().connected())
            S().call("yearOnRecordOpen");
    });
    for (const char *sig : {"notify::dark", "notify::accent-color"})
        g_signal_connect_object(adw_style_manager_get_default(), sig, cb(+[](GObject *, GParamSpec *, GtkWidget *w) {
            static_cast<Story *>(g_object_get_data(G_OBJECT(w), "story"))->restyle();
        }), root, G_CONNECT_DEFAULT);
    g_story = s;
    return root;
}

bool available() { return S().feature("yearOnRecord") && jbool(S().propObj("libraryStatus"), "yearOnRecord"); }

void dropStory()
{
    if (GtkWidget *w = gtk_stack_get_child_by_name(g_host, "story"); w && g_strcmp0(gtk_stack_get_visible_child_name(g_host), "story") != 0)
        gtk_stack_remove(g_host, w);
}

} // namespace

void openYearOnRecord()
{
    if (!g_host || !available() || g_strcmp0(gtk_stack_get_visible_child_name(g_host), "story") == 0)
        return;
    dropStory();   // one that is still fading out
    if (app().sheet && adw_bottom_sheet_get_open(app().sheet))
        adw_bottom_sheet_set_open(app().sheet, FALSE);
    g_set_weak_pointer(&g_focus, gtk_window_get_focus(GTK_WINDOW(app().win)));
    GtkWidget *w = newStory();
    gtk_stack_add_named(g_host, w, "story");
    g_story->message(nullptr);
    g_story->state = "";
    S().call("yearOnRecordOpen");
    gtk_stack_set_visible_child_name(g_host, "story");
    gtk_widget_grab_focus(w);
}

void closeYearOnRecord()
{
    if (!g_host || g_strcmp0(gtk_stack_get_visible_child_name(g_host), "story") != 0)
        return;
    S().call("yearOnRecordClose");
    gtk_stack_set_visible_child_name(g_host, "main");
    if (g_focus && gtk_widget_is_ancestor(g_focus, GTK_WIDGET(g_host)))
        gtk_widget_grab_focus(g_focus);
    g_clear_weak_pointer(&g_focus);
    if (!gtk_stack_get_transition_running(g_host))
        g_idle_add_once(+[](gpointer) { dropStory(); }, nullptr);
}

GtkWidget *yearOnRecordHost(GtkWidget *shell)
{
    GtkCssProvider *css = gtk_css_provider_new();
    gtk_css_provider_load_from_string(css, kCss);
    gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(css), GTK_STYLE_PROVIDER_PRIORITY_USER);
    g_object_unref(css);
    g_host = GTK_STACK(gtk_stack_new());
    gtk_stack_set_transition_type(g_host, GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    gtk_stack_set_transition_duration(g_host, 260);
    gtk_stack_set_hhomogeneous(g_host, FALSE);
    gtk_stack_set_vhomogeneous(g_host, FALSE);
    gtk_stack_add_named(g_host, shell, "main");
    on(g_host, "notify::transition-running", [] {
        if (!gtk_stack_get_transition_running(g_host))
            g_idle_add_once(+[](gpointer) { dropStory(); }, nullptr);
    });
    return GTK_WIDGET(g_host);
}

GtkWidget *yearOnRecordButton()
{
    GtkWidget *b = iconButton("loom-gift-symbolic", "Your Year On Record", {"flat"});
    gtk_widget_set_name(b, "year-on-record");
    onClick(b, [] { openYearOnRecord(); });
    auto sync = [b] { gtk_widget_set_visible(b, available() && !windowCollapsed()); };   // a phone's header has no room: the main menu has it
    S().watchMany(b, {"features", "libraryStatus"}, sync);
    onCollapsedChanged(b, sync);
    return b;
}

void installYearOnRecord()
{
    GSimpleAction *a = g_simple_action_new("year-on-record", nullptr);
    on(a, "activate", [] { openYearOnRecord(); });
    g_action_map_add_action(G_ACTION_MAP(app().gapp), G_ACTION(a));
    S().watchMany(nullptr, {"features", "libraryStatus"}, [a] { g_simple_action_set_enabled(a, available()); });   // disabled hides the menu entry
    auto &h = pageShotHooks();
    h["yor"] = []() -> GtkWidget * { openYearOnRecord(); return nullptr; };
    h["yor-sound"] = []() -> GtkWidget * { soundStart(); return nullptr; };
    h["yor-last"] = []() -> GtkWidget * { if (g_story) g_story->show(g_story->count_() - 1, false); return nullptr; };
    h["yor-bottom"] = []() -> GtkWidget * { if (g_story) for (int i = 0; i < 20; ++i) g_story->scrollPage(1, true); return nullptr; };
    for (const char *kind : {"opening", "timeWellSpent", "topArtist", "soundedLike", "yourComposer", "creditedPerformer", "genres", "shelf", "startToFinish", "biggestMonth",
                             "soundOfYourYear", "topAlbums", "topTracks", "forNext", "endCredits"}) {
        auto find = [k = std::string(kind)] {
            for (size_t i = 0; g_story && i < g_story->shown.size(); ++i)
                if (jstr(g_story->shown[i], "kind") == k)
                    return int(i);
            g_printerr("yor: no page %s\n", k.c_str());
            return -1;
        };
        h[std::string("yor-") + kind] = [find]() -> GtkWidget * { if (const int i = find(); i >= 0) g_story->show(i, false); return nullptr; };
        h[std::string("yorcard-") + kind] = [find]() -> GtkWidget * {
            if (const int i = find(); i >= 0)
                g_story->seed(size_t(i), [i] { openCard(g_story->shown[size_t(i)], g_story->year, g_story->page[size_t(i)]->pal); });
            return nullptr;
        };
    }
}

} // namespace loom::gtk
