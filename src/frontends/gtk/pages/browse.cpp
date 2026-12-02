#include "browse.h"
#include "../spacing.h"

#include "../menus.h"
#include "../selection.h"

#include <algorithm>
#include <map>
#include <set>
#include <tuple>

namespace loom::gtk {

namespace {
Store &S() { return app().store; }

constexpr const char *kCss = R"css(
.banner { border-radius: 12px; background-color: alpha(currentColor, 0.07); }
.banner-scrim { background-image: linear-gradient(to bottom, alpha(black, 0) 30%, alpha(black, 0.72)); }
.banner-text label { color: white; text-shadow: 0 1px 3px alpha(black, 0.55); }
.banner-text label.banner-dim { color: alpha(white, 0.85); }
.hero-card { padding: 18px; }
button.work-card, button.release-card { padding: 12px 14px; }
button.work-card .work-title, button.release-card .release-artist { font-weight: 700; }
.field-name { font-size: 0.75em; font-weight: 700; letter-spacing: 0.5px; }
.source-badge { background-color: alpha(@accent_bg_color, 0.16); color: @accent_color; border-radius: 9999px;
                padding: 1px 8px; font-size: 0.75em; font-weight: 700; }
.genre-tile { border-radius: 12px; background-color: alpha(@accent_bg_color, 0.28); }
.genre-tile .tile-scrim.tile-picked { background-image: none; background-color: alpha(@accent_bg_color, 0.55); }
.genre-tile .tile-scrim { background-image: linear-gradient(to bottom, alpha(black, 0) 25%, alpha(black, 0.72)); }
.genre-tile label { color: white; text-shadow: 0 1px 3px alpha(black, 0.5); }
.genre-tile label.tile-sub { color: alpha(white, 0.85); }
gridview.tile-grid { background: none; padding: 6px 12px 18px 12px; }
gridview.tile-grid > child { padding: 6px; border-radius: 14px; }
gridview.tile-grid > child:hover, gridview.tile-grid > child:focus-within { background: none; }
.rec-row { padding: 10px 12px; }
)css";
} // namespace

void pageNaturalHeight(const Page &p)
{
    // A scroller's viewport gives its child the minimum height by default, which is 0 for a
    // banner (a picture can shrink); the natural height follows the width.
    if (GtkWidget *vp = gtk_widget_get_ancestor(p.body, GTK_TYPE_VIEWPORT))
        gtk_scrollable_set_vscroll_policy(GTK_SCROLLABLE(vp), GTK_SCROLL_NATURAL);
}

void browseStyle()
{
    static bool done = false;
    if (done)
        return;
    done = true;
    GtkCssProvider *css = gtk_css_provider_new();
    gtk_css_provider_load_from_string(css, kCss);
    gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(css), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(css);
}

// ============================================================================================
// slots
// ============================================================================================
GtkWidget *Slots::add(std::function<std::string()> sig, std::function<GtkWidget *()> build)
{
    auto s = std::make_unique<Slot>();
    s->box = vbox(0);
    gtk_widget_set_visible(s->box, FALSE);
    s->sigFn = std::move(sig);
    s->build = std::move(build);
    gtk_box_append(GTK_BOX(m_parent), s->box);
    GtkWidget *box = s->box;
    m_slots.push_back(std::move(s));
    return box;
}

void Slots::refresh(bool force)
{
    for (auto &s : m_slots) {
        const std::string sig = s->sigFn();
        if (s->built && !force && sig == s->sig)
            continue;
        s->built = true;
        s->sig = sig;
        clearChildren(s->box);
        GtkWidget *w = s->build();
        if (w)
            gtk_box_append(GTK_BOX(s->box), w);
        gtk_widget_set_visible(s->box, w != nullptr);
    }
}

std::string sigOf(JsonObject *obj, std::initializer_list<const char *> fields)
{
    std::string out;
    for (const char *f : fields) {
        out += f;
        out += '=';
        if (JsonNode *n = jmember(obj, f))
            out += jsonText(n);
        out += '|';
    }
    return out;
}

// A transparent 16:7 texture: a GtkPicture takes its height-for-width from the paintable's aspect
// ratio, so the banner has its height before the photo arrives (GtkAspectFrame measures 0 here).
static GdkPaintable *ratioPlaceholder()
{
    static GdkTexture *tex = nullptr;
    if (!tex) {
        static const guint8 pixels[16 * 7 * 4] = {0};
        GBytes *bytes = g_bytes_new_static(pixels, sizeof pixels);
        tex = gdk_memory_texture_new(16, 7, GDK_MEMORY_R8G8B8A8, bytes, 16 * 4);
        g_bytes_unref(bytes);
    }
    return GDK_PAINTABLE(tex);
}

static GtkWidget *bannerPicture()
{
    GtkWidget *pic = gtk_picture_new_for_paintable(ratioPlaceholder());
    gtk_picture_set_content_fit(GTK_PICTURE(pic), GTK_CONTENT_FIT_COVER);
    gtk_picture_set_can_shrink(GTK_PICTURE(pic), TRUE);
    return pic;
}

// ============================================================================================
// heroes
// ============================================================================================
GtkWidget *heroBanner(const HeroSpec &s, bool narrow)
{
    browseStyle();
    const bool photo = !s.banner.empty();
    const bool center = narrow && !photo;
    auto textBlock = [&](bool onImage) {
        GtkWidget *t = vbox(sp::xs);
        gtk_widget_set_hexpand(t, TRUE);
        const float xa = center ? 0.5f : 0.0f;
        if (!s.eyebrowMarkup.empty()) {
            GtkWidget *e = linkLabel(s.eyebrowMarkup, {"caption"}, xa);
            if (onImage)
                gtk_widget_add_css_class(e, "banner-dim");
            gtk_label_set_max_width_chars(GTK_LABEL(e), 1);
            gtk_box_append(GTK_BOX(t), e);
        }
        GtkWidget *name = label(s.name, {onImage && narrow ? "title-2" : narrow ? "title-1" : "hero-title"}, xa);
        gtk_label_set_wrap(GTK_LABEL(name), TRUE);
        gtk_label_set_wrap_mode(GTK_LABEL(name), PANGO_WRAP_WORD_CHAR);
        gtk_label_set_lines(GTK_LABEL(name), 2);
        gtk_label_set_ellipsize(GTK_LABEL(name), PANGO_ELLIPSIZE_END);
        gtk_label_set_max_width_chars(GTK_LABEL(name), 1);
        if (center)
            gtk_label_set_justify(GTK_LABEL(name), GTK_JUSTIFY_CENTER);
        gtk_box_append(GTK_BOX(t), name);
        for (const std::string *line : {&s.native, &s.meta}) {
            if (line->empty())
                continue;
            GtkWidget *l = label(*line, {line == &s.native ? "title-4" : "body"}, xa);
            gtk_widget_add_css_class(l, onImage ? "banner-dim" : "dim-label");
            gtk_label_set_wrap(GTK_LABEL(l), TRUE);
            gtk_label_set_max_width_chars(GTK_LABEL(l), 1);
            if (center)
                gtk_label_set_justify(GTK_LABEL(l), GTK_JUSTIFY_CENTER);
            gtk_box_append(GTK_BOX(t), l);
        }
        return t;
    };

    GtkWidget *root = vbox(sp::m);
    if (photo) {
        GtkWidget *ov = gtk_overlay_new();
        gtk_widget_add_css_class(ov, "banner");
        gtk_widget_set_overflow(ov, GTK_OVERFLOW_HIDDEN);
        // The banner is 16:7 whatever shape the photo comes in: a transparent 16:7 picture sizes it, the photo covers it from an
        // overlay (an overlay is no part of the size). As the size-giving child, a square photo made a square banner as tall as the
        // window, its name and buttons under the fold.
        gtk_overlay_set_child(GTK_OVERLAY(ov), bannerPicture());
        GtkWidget *pic = gtk_picture_new();
        gtk_picture_set_content_fit(GTK_PICTURE(pic), GTK_CONTENT_FIT_COVER);
        gtk_picture_set_can_shrink(GTK_PICTURE(pic), TRUE);
        app().art.loadInto(GTK_PICTURE(pic), s.banner, 1600, "16by7");
        gtk_overlay_add_overlay(GTK_OVERLAY(ov), pic);
        GtkWidget *scrim = vbox(0);
        gtk_widget_add_css_class(scrim, "banner-scrim");
        gtk_widget_set_can_target(scrim, FALSE);
        gtk_overlay_add_overlay(GTK_OVERLAY(ov), scrim);
        GtkWidget *text = textBlock(true);
        gtk_widget_add_css_class(text, "banner-text");
        gtk_widget_set_valign(text, GTK_ALIGN_END);
        setMargins(text, sp::m, narrow ? sp::m : sp::xl, narrow ? sp::m : sp::l, narrow ? sp::m : sp::xl);
        if (!narrow && s.buttons) {
            GtkWidget *b = s.buttons(true);
            gtk_widget_set_margin_top(b, sp::s);
            gtk_box_append(GTK_BOX(text), b);
        }
        gtk_overlay_add_overlay(GTK_OVERLAY(ov), text);
        gtk_box_append(GTK_BOX(root), ov);
        if (narrow && s.buttons) {
            GtkWidget *b = s.buttons(false);
            gtk_box_append(GTK_BOX(root), b);
        }
        return root;
    }

    GtkWidget *card = gtk_box_new(narrow ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL, narrow ? sp::m : sp::xl);
    addClasses(card, {"card", "hero-card"});
    if (!s.avatarName.empty()) {
        GtkWidget *av = avatar(s.avatarName, s.avatarImage, narrow ? 120 : 160);
        gtk_widget_set_halign(av, narrow ? GTK_ALIGN_CENTER : GTK_ALIGN_START);
        gtk_widget_set_valign(av, GTK_ALIGN_CENTER);
        gtk_box_append(GTK_BOX(card), av);
    }
    GtkWidget *info = vbox(sp::m);
    gtk_widget_set_hexpand(info, TRUE);
    gtk_widget_set_valign(info, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(info), textBlock(false));
    if (s.buttons) {
        GtkWidget *b = s.buttons(false);
        if (center)
            gtk_widget_set_halign(b, GTK_ALIGN_CENTER);
        gtk_box_append(GTK_BOX(info), b);
    }
    gtk_box_append(GTK_BOX(card), info);
    gtk_box_append(GTK_BOX(root), card);
    return root;
}

// ============================================================================================
// cards
// ============================================================================================
static GtkWidget *clipLabel(const std::string &text, std::initializer_list<const char *> classes, int lines)
{
    GtkWidget *l = label(text, classes);
    if (lines > 1) {   // one line just ellipsizes; wrapping a one-line label makes GTK measure it inconsistently
        gtk_label_set_wrap(GTK_LABEL(l), TRUE);
        gtk_label_set_wrap_mode(GTK_LABEL(l), PANGO_WRAP_WORD_CHAR);
        gtk_label_set_lines(GTK_LABEL(l), lines);
    }
    gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(l), 1);
    return l;
}

GtkWidget *workCard(JsonObject *w, bool detailed, int width)
{
    browseStyle();
    GtkWidget *b = gtk_button_new();
    addClasses(b, {"card", "work-card"});
    GtkWidget *col = vbox(sp::xs);
    gtk_box_append(GTK_BOX(col), clipLabel(jstr(w, "title"), {"work-title"}, 2));
    if (detailed && !jstr(w, "form").empty())
        gtk_box_append(GTK_BOX(col), clipLabel(jstr(w, "form"), {"dim-label"}, 1));
    if (!jstr(w, "composed").empty())
        gtk_box_append(GTK_BOX(col), clipLabel(jstr(w, "composed"), {"dim-label", "caption"}, 1));
    if (detailed && !jstr(w, "description").empty()) {
        GtkWidget *d = clipLabel(jstr(w, "description"), {"dim-label"}, 2);
        gtk_widget_set_margin_top(d, sp::xs);
        gtk_box_append(GTK_BOX(col), d);
    }
    gtk_button_set_child(GTK_BUTTON(b), col);
    if (width > 0)
        gtk_widget_set_size_request(b, width, -1);
    gtk_widget_set_valign(b, GTK_ALIGN_START);
    const std::string key = jstr(w, "key");
    onClick(b, [key] { app().openWork(key); });
    // right-click / long-press: the work's menu (only when the row carries its oid)
    onContextMenu(b, [b, held = J(w)](double x, double y) { openRowMenuAt(b, x, y, "work", held.obj()); });
    return b;
}

GtkWidget *releaseCard(JsonObject *a)
{
    browseStyle();
    GtkWidget *b = gtk_button_new();
    addClasses(b, {"card", "release-card"});
    gtk_widget_set_size_request(b, 340, 140);
    GtkWidget *row = hbox(sp::m);
    GtkWidget *col = vbox(sp::xs);
    gtk_widget_set_hexpand(col, TRUE);
    gtk_widget_set_valign(col, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(col), clipLabel(jstr(a, "artist"), {"release-artist"}, 1));
    gtk_box_append(GTK_BOX(col), clipLabel(jstr(a, "title"), {}, 2));
    if (!jstr(a, "date").empty())
        gtk_box_append(GTK_BOX(col), clipLabel(jstr(a, "date"), {"dim-label", "caption"}, 1));
    const std::string src = jstr(a, "source");
    if (src == "tidal" || src == "qobuz") {
        GtkWidget *badge = label(src == "qobuz" ? "Qobuz" : "TIDAL", {"source-badge"});
        gtk_widget_set_halign(badge, GTK_ALIGN_START);
        gtk_box_append(GTK_BOX(col), badge);
    }
    if (!jstr(a, "review").empty())
        gtk_box_append(GTK_BOX(col), clipLabel(jstr(a, "review"), {"dim-label", "caption"}, 2));
    gtk_box_append(GTK_BOX(row), col);
    GtkWidget *art = cover(jstr(a, "image"), 112);
    gtk_widget_set_valign(art, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(row), art);
    gtk_button_set_child(GTK_BUTTON(b), row);
    const std::string key = jstr(a, "key");
    onClick(b, [key] { app().openAlbum(key); });
    onContextMenu(b, [b, held = J(a)](double x, double y) { openRowMenuAt(b, x, y, "album", held.obj()); });
    return b;
}

GtkWidget *worksShelf(const std::string &title, JsonArray *works, std::function<void()> onMore)
{
    if (jlen(works) == 0)
        return nullptr;
    Shelf s = shelf(title, std::move(onMore));
    for (guint i = 0; i < jlen(works); ++i)
        s.add(workCard(jat(works, i), false, 320));
    return s.root;
}

GtkWidget *peopleShelf(const std::string &title, JsonArray *rows, std::function<void()> onMore)
{
    if (jlen(rows) == 0)
        return nullptr;
    return rowsShelf(title, rows, CellOptions{true, 150, false, "artist"}, std::move(onMore));
}

GtkWidget *releasesShelf(const std::string &title, JsonArray *rows)
{
    if (jlen(rows) == 0)
        return nullptr;
    Shelf s = shelf(title);
    for (guint i = 0; i < jlen(rows); ++i)
        s.add(releaseCard(jat(rows, i)));
    return s.root;
}

GtkWidget *albumsShelf(const std::string &title, JsonArray *rows, std::function<void()> onMore)
{
    if (jlen(rows) == 0)
        return nullptr;
    CellOptions co;
    co.playable = true;
    return rowsShelf(title, rows, co, std::move(onMore));
}

GtkWidget *albumFlow(const std::vector<JsonObject *> &rows, int size)
{
    GtkWidget *wrap = adw_wrap_box_new();
    adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(wrap), sp::l);
    adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(wrap), sp::l);
    gtk_widget_set_valign(wrap, GTK_ALIGN_START);
    CellOptions co;
    co.playable = true;
    co.size = size;
    for (JsonObject *r : rows)
        adw_wrap_box_append(ADW_WRAP_BOX(wrap), albumCell(r, co));
    return wrap;
}

void shelfHeaderInsert(const Shelf &s, GtkWidget *widget)
{
    gtk_widget_set_valign(widget, GTK_ALIGN_CENTER);
    gtk_box_insert_child_after(GTK_BOX(s.header), widget, gtk_widget_get_first_child(s.header));
}

// ============================================================================================
// genre tiles
// ============================================================================================
GtkWidget *genreTile()
{
    browseStyle();
    GtkWidget *ov = gtk_overlay_new();
    addClasses(ov, {"genre-tile"});
    gtk_widget_set_overflow(ov, GTK_OVERFLOW_HIDDEN);
    GtkWidget *pic = bannerPicture();
    gtk_overlay_set_child(GTK_OVERLAY(ov), pic);
    GtkWidget *scrim = vbox(0);
    gtk_widget_add_css_class(scrim, "tile-scrim");
    gtk_widget_set_can_target(scrim, FALSE);
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), scrim);
    GtkWidget *text = vbox(0);
    gtk_widget_set_valign(text, GTK_ALIGN_END);
    gtk_widget_set_can_target(text, FALSE);
    setMargins(text, sp::s, sp::m, sp::m, sp::m);
    GtkWidget *name = label("", {"heading"});
    gtk_label_set_ellipsize(GTK_LABEL(name), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(name), 1);
    GtkWidget *sub = label("", {"caption", "tile-sub"});
    gtk_box_append(GTK_BOX(text), name);
    gtk_box_append(GTK_BOX(text), sub);
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), text);
    // The clamp keeps the photo's own size (600 px) from becoming the tile's natural width.
    GtkWidget *clamp = adw_clamp_new();
    adw_clamp_set_maximum_size(ADW_CLAMP(clamp), 240);
    adw_clamp_set_tightening_threshold(ADW_CLAMP(clamp), 240);
    // Always 16:7, whatever shape the photo is.
    GtkWidget *frame = gtk_aspect_frame_new(0.5f, 0.5f, 16.0f / 7.0f, FALSE);
    gtk_aspect_frame_set_child(GTK_ASPECT_FRAME(frame), ov);
    adw_clamp_set_child(ADW_CLAMP(clamp), frame);
    addKeyboardStop(ov, clamp);
    g_object_set_data(G_OBJECT(clamp), "ov", ov);
    g_object_set_data(G_OBJECT(clamp), "frame", frame);
    g_object_set_data(G_OBJECT(clamp), "pic", pic);
    g_object_set_data(G_OBJECT(clamp), "scrim", scrim);
    g_object_set_data(G_OBJECT(clamp), "name", name);
    g_object_set_data(G_OBJECT(clamp), "sub", sub);
    return clamp;
}

void genreTileSet(GtkWidget *tile, const std::string &name, const std::string &image, const std::string &sub)
{
    gtk_label_set_text(GTK_LABEL(g_object_get_data(G_OBJECT(tile), "name")), name.c_str());
    GtkWidget *sl = GTK_WIDGET(g_object_get_data(G_OBJECT(tile), "sub"));
    gtk_label_set_text(GTK_LABEL(sl), sub.c_str());
    gtk_widget_set_visible(sl, !sub.empty());
    g_object_set_data_full(G_OBJECT(tile), "tile-name", g_strdup(name.c_str()), g_free);
    setKeyboardStopName(tile, name);
    GtkPicture *pic = GTK_PICTURE(g_object_get_data(G_OBJECT(tile), "pic"));
    gtk_picture_set_paintable(pic, ratioPlaceholder());
    if (!image.empty())
        app().art.loadInto(pic, image, 600, "16by7");
}

namespace {
// A mosaic of tiles that fills the width: columns of at least 220 px, 16:7 tiles. The container's
// width comes from a zero-height drawing area's resize signal (no timers).
struct FlowData {
    GtkWidget *wrap = nullptr;
    std::vector<GtkWidget *> tiles;
    int width = 0;
    bool queued = false;
    std::function<void(const std::string &)> open;
    // LB-76: the genres browser uses the shared selection bar (`selectionBar {surface: genres, kind: genre, oids}`, Roon's genrebrowser
    // selection). A picked tile gets the accent wash; its id is the genre's object id.
    Selection *sel = nullptr;
};

std::string tileId(GtkWidget *t)
{
    const char *o = static_cast<const char *>(g_object_get_data(G_OBJECT(t), "tile-oid"));
    return o ? o : "";
}

void flowPaint(FlowData *fd)
{
    for (GtkWidget *t : fd->tiles) {
        GtkWidget *scrim = GTK_WIDGET(g_object_get_data(G_OBJECT(t), "scrim"));
        if (scrim && fd->sel) {
            if (fd->sel->selected(tileId(t)))
                gtk_widget_add_css_class(scrim, "tile-picked");
            else
                gtk_widget_remove_css_class(scrim, "tile-picked");
        }
    }
}

void flowSize(FlowData *fd)
{
    if (fd->width <= 0)
        return;
    const int gap = sp::m;
    const int cols = std::max(2, (fd->width + gap) / (220 + gap));
    const int tw = (fd->width - gap * (cols - 1)) / cols;
    // A 16:7 box in whole pixels: a height rounded down narrows the tile by a pixel or two on each side (14 px between tiles
    // instead of 12). Rounded up, the tile keeps the column's whole width.
    const int th = (tw * 7 + 15) / 16;
    for (GtkWidget *t : fd->tiles) {
        adw_clamp_set_maximum_size(ADW_CLAMP(t), tw);
        adw_clamp_set_tightening_threshold(ADW_CLAMP(t), tw);
        gtk_widget_set_size_request(t, tw, -1);
        if (auto *frame = static_cast<GtkWidget *>(g_object_get_data(G_OBJECT(t), "frame")))
            gtk_widget_set_size_request(frame, -1, th);
    }
}

void flowSizeLater(FlowData *fd, GtkWidget *root)
{
    if (fd->queued)
        return;
    fd->queued = true;
    g_idle_add_once(+[](gpointer p) {
        auto *pair = static_cast<std::pair<FlowData *, GtkWidget *> *>(p);
        if (g_object_get_data(G_OBJECT(pair->second), "flow-data") == pair->first) {
            pair->first->queued = false;
            flowSize(pair->first);
        }
        g_object_unref(pair->second);
        delete pair;
    }, new std::pair<FlowData *, GtkWidget *>(fd, GTK_WIDGET(g_object_ref(root))));
}

GtkWidget *flowRoot(std::function<void(const std::string &)> open)
{
    auto *fd = new FlowData;
    fd->open = std::move(open);
    GtkWidget *root = vbox(0);
    GtkWidget *probe = gtk_drawing_area_new();
    gtk_widget_set_hexpand(probe, TRUE);
    gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(probe), 0);
    gtk_box_append(GTK_BOX(root), probe);
    fd->wrap = adw_wrap_box_new();
    adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(fd->wrap), sp::m);
    adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(fd->wrap), sp::m);
    gtk_box_append(GTK_BOX(root), fd->wrap);
    g_object_set_data_full(G_OBJECT(root), "flow-data", fd, +[](gpointer p) { delete static_cast<FlowData *>(p); });
    g_signal_connect_data(probe, "resize", cb(+[](GtkDrawingArea *, int w, int, gpointer ud) {
        auto *pair = static_cast<std::pair<FlowData *, GtkWidget *> *>(ud);
        if (pair->first->width != w) {
            pair->first->width = w;
            flowSizeLater(pair->first, pair->second);
        }
    }), new std::pair<FlowData *, GtkWidget *>(fd, root),   // root outlives its probe
        +[](gpointer p, GClosure *) { delete static_cast<std::pair<FlowData *, GtkWidget *> *>(p); }, GConnectFlags(0));
    return root;
}

// Right-click, long-press and the Menu key on a genre tile: Roon's genre menu for that genre (its object id).
void genreTileMenu(GtkWidget *tile, const std::string &oid, const std::string &name)
{
    if (oid.empty())
        return;
    const J hint{{"title", name}, {"subtitle", "Genre"}, {"context", "grid"}};
    onContextMenu(tile, [tile, oid, hint](double x, double y) { openItemMenuAt(tile, x, y, "genre", oid, hint); });
    GtkEventController *keys = gtk_event_controller_key_new();
    g_signal_connect_data(keys, "key-pressed", cb(+[](GtkEventControllerKey *, guint keyval, guint, GdkModifierType state, gpointer ud) -> gboolean {
        if (keyval != GDK_KEY_Menu && !(keyval == GDK_KEY_F10 && (state & GDK_SHIFT_MASK)))
            return FALSE;
        auto *a = static_cast<std::tuple<GtkWidget *, std::string, J> *>(ud);
        GtkWidget *t = std::get<0>(*a);
        openItemMenuAt(t, gtk_widget_get_width(t) / 2.0, gtk_widget_get_height(t) / 2.0, "genre", std::get<1>(*a), std::get<2>(*a));
        return TRUE;
    }), new std::tuple<GtkWidget *, std::string, J>(tile, oid, hint),
        +[](gpointer p, GClosure *) { delete static_cast<std::tuple<GtkWidget *, std::string, J> *>(p); }, GConnectFlags(0));
    gtk_widget_add_controller(tile, keys);
}

void flowFill(GtkWidget *root, const std::vector<std::array<std::string, 3>> &rows, const std::vector<std::string> &oids = {})
{
    auto *fd = static_cast<FlowData *>(g_object_get_data(G_OBJECT(root), "flow-data"));
    clearChildren(fd->wrap);
    fd->tiles.clear();
    for (const auto &r : rows) {
        GtkWidget *tile = genreTile();
        genreTileSet(tile, r[0], r[1], r[2]);
        const std::string name = r[0];
        const size_t i = size_t(&r - rows.data());
        const std::string oid = i < oids.size() ? oids[i] : std::string();
        g_object_set_data_full(G_OBJECT(tile), "tile-oid", g_strdup(oid.c_str()), g_free);
        Selection *sel = oid.empty() ? nullptr : fd->sel;
        if (sel) {
            GtkWidget *check = gtk_check_button_new();
            addClasses(check, {"selection-mode"});
            gtk_widget_set_halign(check, GTK_ALIGN_START);
            gtk_widget_set_valign(check, GTK_ALIGN_START);
            setMargins(check, sp::s);
            gtk_widget_set_name(check, "row-check");
            gtk_widget_set_visible(check, sel->on());
            g_object_set_data(G_OBJECT(check), "sel-follows-mode", GINT_TO_POINTER(1));
            gtk_accessible_update_property(GTK_ACCESSIBLE(check), GTK_ACCESSIBLE_PROPERTY_LABEL, ("Select " + name).c_str(), -1);
            sel->attach(check, [oid] { return oid; });
            gtk_overlay_add_overlay(GTK_OVERLAY(g_object_get_data(G_OBJECT(tile), "ov")), check);
            on(check, "toggled", [fd] { flowPaint(fd); });
        }
        onActivate(tile, [fd, name, oid, sel] {
            if (sel) {
                if (sel->ctrlClick(oid)) {
                    flowPaint(fd);
                    return;
                }
                if (sel->on()) {
                    sel->toggle(oid);
                    flowPaint(fd);
                    return;
                }
            }
            fd->open(name);
        });
        if (i < oids.size())
            genreTileMenu(tile, oids[i], name);
        adw_wrap_box_append(ADW_WRAP_BOX(fd->wrap), tile);
        fd->tiles.push_back(tile);
    }
    flowSize(fd);
    flowPaint(fd);
}
} // namespace

void TileGrid::set(const std::vector<std::array<std::string, 3>> &rows) const { flowFill(widget, rows); }

Selection *genreGridSelection(GtkWidget *grid) { return static_cast<Selection *>(g_object_get_data(G_OBJECT(grid), "selection")); }

TileGrid tileGrid(std::function<void(const std::string &)> open)
{
    TileGrid g;
    g.widget = flowRoot(std::move(open));
    return g;
}

GtkWidget *genreModelGrid(const std::string &modelId)
{
    GtkWidget *root = flowRoot([](const std::string &n) { app().openGenre(n); });
    auto *fd = static_cast<FlowData *>(g_object_get_data(G_OBJECT(root), "flow-data"));
    auto *sel = new Selection;
    sel->surface = "genres";
    sel->kind = "genre";
    sel->context = "grid";
    const std::string mid = modelId;
    sel->total = [mid] { return S().model(mid)->count(); };
    sel->allIds = [mid] {
        std::vector<std::string> v;
        Model *m = S().model(mid);
        for (int i = 0; i < m->count(); ++i)
            if (JsonObject *r = m->row(i))
                v.push_back(jstr(r, "oid"));
        return v;
    };
    sel->singleHint = [mid](const std::string &oid) {
        J hint{{"context", "grid"}, {"subtitle", "Genre"}};
        Model *m = S().model(mid);
        for (int i = 0; i < m->count(); ++i)
            if (JsonObject *r = m->row(i); r && jstr(r, "oid") == oid)
                hint.set("title", jstr(r, "title")).set("image", jstr(r, "image"));
        return hint;
    };
    g_object_set_data_full(G_OBJECT(root), "selection", sel, +[](gpointer d) { delete static_cast<Selection *>(d); });
    fd->sel = sel;
    auto fill = [root, modelId](const ModelChange &) {
        Model *m = S().model(modelId);
        std::vector<std::array<std::string, 3>> rows;
        std::vector<std::string> oids;
        for (int i = 0; i < m->count(); ++i)
            if (JsonObject *r = m->row(i)) {
                rows.push_back({jstr(r, "title").empty() ? jstr(r, "key") : jstr(r, "title"), jstr(r, "image"), jstr(r, "trailing")});
                oids.push_back(jstr(r, "oid"));
            }
        flowFill(root, rows, oids);
    };
    gutterMargins(root, sp::s, sp::xl);
    S().watchModel(root, modelId, fill);
    fill({});
    return root;
}

// ============================================================================================
// controls
// ============================================================================================
void OptionsButton::set(const std::string &text, const std::vector<OptionSection> &sections, const std::vector<OptionToggle> &toggles) const
{
    GtkWidget *mb = widget;
    GtkWidget *pop = GTK_WIDGET(g_object_get_data(G_OBJECT(mb), "pop"));
    GtkWidget *list = GTK_WIDGET(g_object_get_data(G_OBJECT(mb), "list"));
    const OptionsButton *self = this;
    gtk_menu_button_set_label(GTK_MENU_BUTTON(mb), text.c_str());
    clearChildren(list);
    for (const OptionSection &sec : sections) {
        if (!sec.title.empty()) {
            GtkWidget *head = label(sec.title, {"heading", "dim-label"});
            setMargins(head, sp::s, sp::m, sp::xs, sp::m);
            gtk_box_append(GTK_BOX(list), head);
        }
        for (const OptionItem &it : sec.items) {
            GtkWidget *b = gtk_button_new();
            addClasses(b, {"flat", "sort-row"});
            gtk_widget_set_name(b, ("option-" + it.value).c_str());   // the steps hook finds the entry by this
            GtkWidget *row = hbox(sp::m);
            GtkWidget *t = label(it.text);
            gtk_widget_set_hexpand(t, TRUE);
            gtk_box_append(GTK_BOX(row), t);
            if (it.selected) {
                addClasses(t, {"accent", "heading"});
                const char *icon = it.dir < 0 ? "object-select-symbolic" : it.dir ? "view-sort-ascending-symbolic" : "view-sort-descending-symbolic";
                GtkWidget *ic = gtk_image_new_from_icon_name(icon);
                gtk_widget_add_css_class(ic, "accent");
                if (it.dir >= 0)
                    gtk_widget_set_tooltip_text(ic, it.dir ? "Ascending" : "Descending");
                gtk_box_append(GTK_BOX(row), ic);
            }
            gtk_button_set_child(GTK_BUTTON(b), row);
            const std::string section = sec.id, value = it.value;
            onClick(b, [self, pop, section, value] {
                gtk_popover_popdown(GTK_POPOVER(pop));
                if (self->onChosen)
                    self->onChosen(section, value);
            });
            gtk_box_append(GTK_BOX(list), b);
        }
    }
    if (!toggles.empty()) {
        gtk_box_append(GTK_BOX(list), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
        for (const OptionToggle &tg : toggles) {
            GtkWidget *cb = gtk_check_button_new_with_label(tg.text.c_str());
            gtk_check_button_set_active(GTK_CHECK_BUTTON(cb), tg.checked);
            setMargins(cb, sp::s, sp::m, sp::s, sp::m);
            const std::string value = tg.value;
            on(cb, "toggled", [self, pop, value] {
                gtk_popover_popdown(GTK_POPOVER(pop));
                if (self->onToggled)
                    self->onToggled(value);
            });
            gtk_box_append(GTK_BOX(list), cb);
        }
    }
}

OptionsButton *optionsButton(const std::string &tooltip)
{
    auto *o = new OptionsButton;
    GtkWidget *mb = gtk_menu_button_new();
    gtk_menu_button_set_always_show_arrow(GTK_MENU_BUTTON(mb), TRUE);
    gtk_widget_set_tooltip_text(mb, tooltip.c_str());
    gtk_widget_set_valign(mb, GTK_ALIGN_CENTER);
    GtkWidget *pop = gtk_popover_new();
    adaptivePopover(pop, tooltip);
    gtk_widget_add_css_class(pop, "menu");
    GtkWidget *list = vbox(0);
    setMargins(list, sp::s);
    gtk_popover_set_child(GTK_POPOVER(pop), list);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), pop);
    g_object_set_data(G_OBJECT(mb), "pop", pop);
    g_object_set_data(G_OBJECT(mb), "list", list);
    g_object_set_data_full(G_OBJECT(mb), "opts", o, +[](gpointer p) { delete static_cast<OptionsButton *>(p); });
    o->widget = mb;
    return o;
}

GtkWidget *filterEntry(const std::string &placeholder, std::function<void(const std::string &)> changed)
{
    GtkWidget *e = gtk_search_entry_new();
    gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(e), placeholder.c_str());
    gtk_search_entry_set_search_delay(GTK_SEARCH_ENTRY(e), 350);
    gtk_editable_set_width_chars(GTK_EDITABLE(e), 16);
    gtk_widget_set_valign(e, GTK_ALIGN_CENTER);
    on(e, "search-changed", [e, changed] {
        if (g_object_get_data(G_OBJECT(e), "sync"))
            return;
        changed(gtk_editable_get_text(GTK_EDITABLE(e)));
    });
    return e;
}

void filterEntrySet(GtkWidget *e, const std::string &text)
{
    if (text == gtk_editable_get_text(GTK_EDITABLE(e)))
        return;
    g_object_set_data(G_OBJECT(e), "sync", GINT_TO_POINTER(1));
    gtk_editable_set_text(GTK_EDITABLE(e), text.c_str());
    g_object_set_data(G_OBJECT(e), "sync", nullptr);
}

GtkWidget *toggleButton(const char *icon, const std::string &text, const std::string &tooltip, std::function<void(bool)> toggled)
{
    GtkWidget *b = gtk_toggle_button_new();
    if (text.empty()) {
        gtk_button_set_icon_name(GTK_BUTTON(b), icon);
    } else {
        GtkWidget *c = adw_button_content_new();
        adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(c), icon);
        adw_button_content_set_label(ADW_BUTTON_CONTENT(c), text.c_str());
        gtk_button_set_child(GTK_BUTTON(b), c);
    }
    gtk_widget_set_tooltip_text(b, tooltip.c_str());
    gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
    on(b, "toggled", [b, toggled] {
        if (g_object_get_data(G_OBJECT(b), "sync"))
            return;
        toggled(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(b)));
    });
    return b;
}

void toggleButtonSet(GtkWidget *b, bool on)
{
    if (bool(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(b))) == on)
        return;
    g_object_set_data(G_OBJECT(b), "sync", GINT_TO_POINTER(1));
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(b), on);
    g_object_set_data(G_OBJECT(b), "sync", nullptr);
}

GtkWidget *segmented(const std::vector<std::pair<std::string, std::string>> &options, const std::string &current, std::function<void(const std::string &)> picked)
{
    GtkWidget *g = adw_toggle_group_new();
    gtk_widget_set_valign(g, GTK_ALIGN_CENTER);
    for (const auto &[value, text] : options) {
        AdwToggle *t = adw_toggle_new();
        adw_toggle_set_name(t, value.c_str());
        adw_toggle_set_label(t, text.c_str());
        adw_toggle_group_add(ADW_TOGGLE_GROUP(g), t);
    }
    adw_toggle_group_set_active_name(ADW_TOGGLE_GROUP(g), current.c_str());
    on(g, "notify::active-name", [g, picked] {
        if (g_object_get_data(G_OBJECT(g), "sync"))
            return;
        if (const char *n = adw_toggle_group_get_active_name(ADW_TOGGLE_GROUP(g)))
            picked(n);
    });
    return g;
}

void segmentedSet(GtkWidget *g, const std::string &current)
{
    const char *cur = adw_toggle_group_get_active_name(ADW_TOGGLE_GROUP(g));
    if (cur && current == cur)
        return;
    g_object_set_data(G_OBJECT(g), "sync", GINT_TO_POINTER(1));
    adw_toggle_group_set_active_name(ADW_TOGGLE_GROUP(g), current.c_str());
    g_object_set_data(G_OBJECT(g), "sync", nullptr);
}

J mergedView(JsonObject *view, const ViewDelta &delta)
{
    J out;
    if (view) {
        GList *members = json_object_get_members(view);
        for (GList *it = members; it; it = it->next) {
            const char *k = static_cast<const char *>(it->data);
            bool skip = false;
            for (const auto &d : delta)
                skip = skip || d.first == k;
            if (!skip)
                out.set(k, Jv(json_node_copy(json_object_get_member(view, k))));
        }
        g_list_free(members);
    }
    for (const auto &[k, v] : delta)
        if (v)
            out.set(k.c_str(), *v);
    return out;
}

std::string pluralForm(std::string form)
{
    form = lower(form);
    const size_t n = form.size();
    if (n >= 2 && form[n - 1] == 'y' && std::string("aeiou").find(form[n - 2]) == std::string::npos)
        return form.substr(0, n - 1) + "ies";
    for (const std::string end : {"s", "x", "ch", "sh"})
        if (n >= end.size() && form.compare(n - end.size(), std::string::npos, end) == 0)
            return form + "es";
    return form + "s";
}

void onNearEnd(GtkWidget *scroller, GtkWidget *, double px, std::function<void()> fn)
{
    GtkAdjustment *adj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(scroller));
    auto check = [adj, px, fn] {
        if (gtk_adjustment_get_upper(adj) - gtk_adjustment_get_value(adj) - gtk_adjustment_get_page_size(adj) < px)
            fn();
    };
    on(adj, "value-changed", check);
    on(adj, "changed", check);
}

} // namespace loom::gtk
