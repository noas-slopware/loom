#include "service-common.h"
#include "../spacing.h"

#include "../menus.h"

#include <algorithm>
#include <memory>
#include <set>

namespace loom::gtk::svc {

namespace {

Store &S() { return app().store; }

constexpr const char *kCss = R"css(
.svc-card { border-radius: 16px; background-color: alpha(currentColor, 0.10); }
.svc-card .svc-scrim { background: linear-gradient(to bottom, alpha(black, 0.58), alpha(black, 0.30) 55%, alpha(black, 0.66)); border-radius: 16px; }
.svc-card:hover .svc-scrim { background: linear-gradient(to bottom, alpha(black, 0.46), alpha(black, 0.20) 55%, alpha(black, 0.56)); }
.svc-card label, .svc-card image.svc-ink { color: white; }
.svc-card .svc-tag { font-size: 0.75rem; font-weight: 700; letter-spacing: 0.08em; }
.svc-card .svc-title { font-weight: 800; }
.svc-card button.circular { box-shadow: 0 1px 4px alpha(black, 0.35); }
.svc-genre { border-radius: 12px; min-height: 64px; min-width: 168px; padding: 8px 14px; font-weight: 700; font-size: 1.1em; }
.svc-track { border-radius: 10px; padding: 6px 4px 6px 6px; }
.svc-track:hover { background-color: alpha(currentColor, 0.06); }
.svc-explicit { background-color: alpha(currentColor, 0.14); border-radius: 3px; padding: 0 4px; font-size: 0.7rem; font-weight: 700; min-height: 14px; }
.svc-date { margin-top: 6px; }
.svc-after-date { margin-top: 0; }
.svc-mix .svc-mix-play { box-shadow: 0 1px 6px alpha(black, 0.4); }
)css";

struct Held {
    JsonObject *row = nullptr;
    void set(JsonObject *r)
    {
        if (row)
            json_object_unref(row);
        row = r ? json_object_ref(r) : nullptr;
    }
    ~Held()
    {
        if (row)
            json_object_unref(row);
    }
};

using SetFn = std::function<void(JsonObject *)>;

void attachSet(GtkWidget *w, SetFn fn)
{
    g_object_set_data_full(G_OBJECT(w), "svc-set", new SetFn(std::move(fn)), +[](gpointer p) { delete static_cast<SetFn *>(p); });
}

std::string titleOf(JsonObject *row) { return jstr(row, "title").empty() ? jstr(row, "name") : jstr(row, "title"); }

GtkWidget *ellipsized(GtkWidget *l)
{
    gtk_label_set_wrap(GTK_LABEL(l), FALSE);
    gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(l), 1);
    return l;
}

// --- cover cells -----------------------------------------------------------------------------
GtkWidget *coverCell(bool artist)
{
    CellOptions o;
    o.round = artist;
    o.size = artist ? 150 : 168;
    o.playable = !artist;
    o.kind = artist ? "artist" : "album";
    auto *ac = new AlbumCell(o);
    GtkWidget *root = ac->widget();
    GtkWidget *date = nullptr;
    if (!artist) {
        date = label("", {"dim-label", "caption", "svc-date"});
        gtk_box_insert_child_after(GTK_BOX(root), date, gtk_widget_get_first_child(root));
        if (GtkWidget *title = gtk_widget_get_next_sibling(date))
            gtk_widget_add_css_class(title, "svc-after-date");
    }
    // A two-line title is measured at the cell's width, or the shelf cuts the last line off.
    GtkWidget *titleLabel = date ? gtk_widget_get_next_sibling(date) : gtk_widget_get_next_sibling(gtk_widget_get_first_child(root));
    if (titleLabel) {
        gtk_widget_set_size_request(titleLabel, o.size, -1);
        gtk_label_set_max_width_chars(GTK_LABEL(titleLabel), 16);
    }
    attachSet(root, [ac, date, artist](JsonObject *r) {
        ac->set(r);
        if (artist && !jstr(r, "showsText").empty())   // nugs artists: "1 Show" / "N Shows"
            ac->setLines(jstr(r, "showsText"), "");
        if (date) {
            const std::string d = jstr(r, "date");
            gtk_label_set_text(GTK_LABEL(date), d.c_str());
            gtk_widget_set_visible(date, !d.empty());
        }
    });
    return root;
}

// --- wide playlist card ----------------------------------------------------------------------
GtkWidget *playlistCard(int width, bool tidal)
{
    auto held = std::make_shared<Held>();
    GtkWidget *frame = gtk_aspect_frame_new(0.5f, 0.5f, 1.0f / 0.74f, FALSE);
    gtk_widget_set_valign(frame, GTK_ALIGN_START);
    if (width > 0) {
        gtk_widget_set_size_request(frame, width, int(width * 0.74));
        gtk_widget_set_halign(frame, GTK_ALIGN_START);
    }
    GtkWidget *ov = gtk_overlay_new();
    gtk_widget_add_css_class(ov, "svc-card");
    gtk_widget_set_overflow(ov, GTK_OVERFLOW_HIDDEN);
    gtk_aspect_frame_set_child(GTK_ASPECT_FRAME(frame), ov);
    GtkWidget *pic = gtk_picture_new();
    gtk_picture_set_content_fit(GTK_PICTURE(pic), GTK_CONTENT_FIT_COVER);
    gtk_picture_set_can_shrink(GTK_PICTURE(pic), TRUE);
    gtk_overlay_set_child(GTK_OVERLAY(ov), pic);
    GtkWidget *scrim = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(scrim, "svc-scrim");
    gtk_widget_set_can_target(scrim, FALSE);
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), scrim);

    GtkWidget *content = vbox(sp::s);
    setMargins(content, sp::l);
    GtkWidget *tag = hbox(sp::s);
    if (tidal) {   // the TIDAL mark is TIDAL's: other services' cards just say PLAYLIST
        GtkWidget *mark = tidalMark(14);
        gtk_widget_add_css_class(mark, "svc-ink");
        gtk_box_append(GTK_BOX(tag), mark);
    }
    gtk_box_append(GTK_BOX(tag), label("PLAYLIST", {"svc-tag"}));
    gtk_box_append(GTK_BOX(content), tag);
    GtkWidget *title = label("", {"title-3", "svc-title"});
    gtk_label_set_wrap(GTK_LABEL(title), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(title), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_lines(GTK_LABEL(title), 3);
    gtk_label_set_ellipsize(GTK_LABEL(title), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(title), 1);
    gtk_widget_set_vexpand(title, TRUE);
    gtk_widget_set_valign(title, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(content), title);
    GtkWidget *play = gtk_button_new_from_icon_name("media-playback-start-symbolic");
    addClasses(play, {"circular", "suggested-action"});
    gtk_widget_set_halign(play, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(content), play);
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), content);

    onClick(play, [held] { playPlaylist(held->row); });
    onActivate(frame, [held] {
        if (held->row)
            app().openPlaylist(jstr(held->row, "oid"));
    });
    addKeyboardStop(ov, frame);
    onContextMenu(frame, [frame, held](double x, double y) {
        if (held->row)
            openRowMenuAt(frame, x, y, "playlist", held->row);
    });
    attachSet(frame, [held, pic, title, play, frame](JsonObject *r) {
        held->set(r);
        gtk_label_set_text(GTK_LABEL(title), jstr(r, "title").c_str());
        gtk_widget_set_tooltip_text(play, ("Play " + jstr(r, "title")).c_str());
        setKeyboardStopName(frame, jstr(r, "title"));
        app().art.loadInto(GTK_PICTURE(pic), jstr(r, "image"), 640, "1by1");
    });
    return frame;
}

// --- mix card --------------------------------------------------------------------------------
GtkWidget *mixCard()
{
    auto held = std::make_shared<Held>();
    GtkWidget *root = vboxFocus(sp::xs);
    gtk_widget_add_css_class(root, "svc-mix");
    gtk_widget_set_size_request(root, 168, -1);
    gtk_widget_set_halign(root, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(root, GTK_ALIGN_START);
    GtkWidget *ov = gtk_overlay_new();
    GtkWidget *art = cover("", 168, CoverShape::Square, "loom-playlist-symbolic");
    gtk_overlay_set_child(GTK_OVERLAY(ov), art);
    GtkWidget *play = gtk_button_new_from_icon_name("media-playback-start-symbolic");
    addClasses(play, {"circular", "suggested-action", "svc-mix-play"});
    gtk_widget_set_halign(play, GTK_ALIGN_END);
    gtk_widget_set_valign(play, GTK_ALIGN_END);
    setMargins(play, sp::s);
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), play);
    gtk_box_append(GTK_BOX(root), ov);
    GtkWidget *title = label("", {"cell-title"});
    gtk_widget_set_margin_top(title, sp::s);
    ellipsized(title);
    GtkWidget *sub = label("", {"dim-label", "caption"});
    gtk_label_set_wrap(GTK_LABEL(sub), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(sub), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_lines(GTK_LABEL(sub), 2);
    gtk_label_set_ellipsize(GTK_LABEL(sub), PANGO_ELLIPSIZE_END);
    gtk_widget_set_size_request(sub, 168, 36);
    gtk_box_append(GTK_BOX(root), title);
    gtk_box_append(GTK_BOX(root), sub);
    onClick(play, [held] { playPlaylist(held->row); });
    onActivate(root, [held] {
        if (held->row)
            app().openPlaylist(jstr(held->row, "oid"));
    });
    onContextMenu(root, [root, held](double x, double y) {
        if (held->row)
            openRowMenuAt(root, x, y, "playlist", held->row);
    });
    attachSet(root, [held, art, title, sub, play](JsonObject *r) {
        held->set(r);
        coverSetKey(art, jstr(r, "image"));
        gtk_label_set_text(GTK_LABEL(title), jstr(r, "title").c_str());
        gtk_widget_set_tooltip_text(title, jstr(r, "title").c_str());
        gtk_label_set_text(GTK_LABEL(sub), jstr(r, "subtitle").c_str());
        gtk_widget_set_visible(sub, !jstr(r, "subtitle").empty());
        gtk_widget_set_tooltip_text(play, ("Play " + jstr(r, "title")).c_str());
    });
    return root;
}

// --- genre / mood tile -----------------------------------------------------------------------
GtkWidget *genreTile(const std::string &service, const std::string &kind)
{
    auto held = std::make_shared<Held>();
    GtkWidget *b = gtk_button_new();
    addClasses(b, {"suggested-action", "svc-genre"});
    GtkWidget *l = label("", {}, 0.5f);
    gtk_label_set_wrap(GTK_LABEL(l), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(l), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_lines(GTK_LABEL(l), 2);
    gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(l), 1);
    gtk_label_set_justify(GTK_LABEL(l), GTK_JUSTIFY_CENTER);
    gtk_button_set_child(GTK_BUTTON(b), l);
    gtk_widget_set_size_request(b, 168, 64);
    gtk_widget_set_valign(b, GTK_ALIGN_START);
    onClick(b, [held, service, kind] { openGenreTile(service, kind, held->row); });
    attachSet(b, [held, l](JsonObject *r) {
        held->set(r);
        gtk_label_set_text(GTK_LABEL(l), titleOf(r).c_str());
    });
    return b;
}

} // namespace

// ============================================================================================
// specs
// ============================================================================================
std::string Spec::key() const
{
    std::string k = service + "/" + method;
    if (!argPath.empty())
        k += "/" + argPath;
    return k;
}

J Spec::call(bool more) const
{
    J c{{"service", service}, {"method", method}, {"key", key()}};
    if (!argKind.empty()) {
        c.set("kind", argKind);
        c.set("name", argName);
        c.set("path", argPath);
    } else if (!argPath.empty()) {
        c.set("path", argPath);   // Qobuz: comma separated genre ids
    }
    if (more)
        c.set("more", true);
    return c;
}

std::string Spec::json() const
{
    J o{{"service", service}, {"method", method}, {"title", title}, {"kind", kind}};
    if (!argKind.empty() || !argPath.empty())
        o.set("args", J{{"kind", argKind}, {"name", argName}, {"path", argPath}});
    return o.text();
}

Spec Spec::parse(const std::string &text)
{
    Spec s;
    JsonNode *n = jsonParse(text);
    if (JsonObject *o = jobj(n)) {
        if (!jstr(o, "service").empty())
            s.service = jstr(o, "service");
        s.method = jstr(o, "method");
        s.title = jstr(o, "title");
        s.kind = jstr(o, "kind");
        if (JsonObject *a = jobj(o, "args")) {
            s.argKind = jstr(a, "kind");
            s.argName = jstr(a, "name");
            s.argPath = jstr(a, "path");
        }
    }
    if (n)
        json_node_unref(n);
    return s;
}

// ============================================================================================
// small pieces
// ============================================================================================
void css()
{
    static bool done = false;
    if (done)
        return;
    done = true;
    GtkCssProvider *p = gtk_css_provider_new();
    gtk_css_provider_load_from_string(p, kCss);
    gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(p), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(p);
}

GtkWidget *tidalMark(int pixelSize)
{
    GtkWidget *i = gtk_image_new_from_icon_name("loom-tidal-symbolic");
    gtk_image_set_pixel_size(GTK_IMAGE(i), pixelSize);
    gtk_widget_set_valign(i, GTK_ALIGN_CENTER);
    return i;
}

std::string serviceName(const std::string &id)
{
    JsonArray *svcs = S().propArr("services");
    for (guint i = 0; i < jlen(svcs); ++i)
        if (jstr(jat(svcs, i), "id") == id)
            return jstr(jat(svcs, i), "name");
    return id == "tidal" ? "TIDAL" : id;
}

void markTitle(const Page &p, const std::string &service)
{
    if (service != "tidal")
        return;
    GtkWidget *box = hbox(sp::s);
    g_object_ref(p.title);
    adw_header_bar_set_title_widget(ADW_HEADER_BAR(p.header), box);
    gtk_box_append(GTK_BOX(box), tidalMark(18));
    gtk_box_append(GTK_BOX(box), GTK_WIDGET(p.title));
    g_object_unref(p.title);
}

GtkWidget *explicitBadge()
{
    GtkWidget *e = label("E", {"svc-explicit"});
    gtk_widget_set_tooltip_text(e, "Explicit");
    gtk_widget_set_valign(e, GTK_ALIGN_CENTER);
    return e;
}

GtkWidget *sourceMarks(JsonObject *row)
{
    const bool tidal = jbool(row, "tidal"), lib = jbool(row, "inLibrary");
    if (!tidal && !lib)
        return nullptr;
    GtkWidget *b = hbox(sp::s);
    gtk_widget_add_css_class(b, "dim-label");
    if (tidal) {
        GtkWidget *m = tidalMark(14);
        gtk_widget_set_tooltip_text(m, "TIDAL");
        gtk_box_append(GTK_BOX(b), m);
    }
    if (lib) {
        GtkWidget *i = gtk_image_new_from_icon_name("folder-music-symbolic");
        gtk_image_set_pixel_size(GTK_IMAGE(i), 14);
        gtk_widget_set_tooltip_text(i, "In your library");
        gtk_box_append(GTK_BOX(b), i);
    }
    return b;
}

namespace {
std::set<GtkWidget *> &arrowBoxes()
{
    static std::set<GtkWidget *> s;
    return s;
}
bool g_compact = false;
void applyCompact(GtkWidget *arrows)
{
    g_object_set_data(G_OBJECT(arrows), "force-hidden", g_compact ? GINT_TO_POINTER(1) : nullptr);
    if (g_compact)
        gtk_widget_set_visible(arrows, FALSE);
}
} // namespace

void shelvesCompact(bool compact)
{
    g_compact = compact;
    for (GtkWidget *a : arrowBoxes()) {
        applyCompact(a);
        if (!compact)
            if (GtkWidget *sw = g_object_get_data(G_OBJECT(a), "shelf-scroller") ? GTK_WIDGET(g_object_get_data(G_OBJECT(a), "shelf-scroller")) : nullptr)
                g_signal_emit_by_name(gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(sw)), "changed");
    }
}

void openMore(const Spec &spec) { app().go("servicemore", {{"spec", spec.json()}}); }

void openGenreTile(const std::string &service, const std::string &shelfKind, JsonObject *row)
{
    if (!row)
        return;
    app().go("servicegenre", {{"spec", J{{"service", service}, {"kind", shelfKind == "moods" || shelfKind == "mood" ? "mood" : "genre"},
                                         {"name", titleOf(row)}, {"path", jstr(row, "path")}}.text()}});
}

void playPlaylist(JsonObject *row)
{
    if (row)
        S().call("playHome", J{{"kind", "playlist"}, {"oid", jstr(row, "oid")}, {"how", "now"}});
}

void playTrack(JsonObject *row)
{
    if (row)
        S().call("trackAction", J{{"oid", jstr(row, "oid")}, {"action", "now"}});
}

void trackMenu(GtkWidget *anchor, JsonObject *row)
{
    if (!row)
        return;
    J hint{{"title", jstr(row, "title")}, {"subtitle", jstr(row, "artist")}, {"image", jstr(row, "image")}};
    if (!jstr(row, "albumKey").empty())
        hint.set("albumKey", jstr(row, "albumKey"));
    hint.set("context", "search");
    openItemMenu(anchor, "track", jstr(row, "oid"), hint);
}

// ============================================================================================
// cells
// ============================================================================================
GtkWidget *trackCellMake()
{
    auto held = std::make_shared<Held>();
    GtkWidget *root = hboxFocus(sp::m);
    gtk_widget_add_css_class(root, "svc-track");
    gtk_widget_set_size_request(root, 250, -1);
    GtkWidget *art = cover("", 52, CoverShape::Square, "audio-x-generic-symbolic");
    gtk_widget_set_valign(art, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(root), art);

    GtkWidget *texts = vbox(sp::xs);
    gtk_widget_set_hexpand(texts, TRUE);
    gtk_widget_set_valign(texts, GTK_ALIGN_CENTER);
    GtkWidget *title = label("", {"heading"});
    ellipsized(title);
    gtk_box_append(GTK_BOX(texts), title);
    GtkWidget *album = ellipsized(linkLabel("", {"caption", "dim-label"}));
    GtkWidget *artist = ellipsized(linkLabel("", {"caption", "dim-label"}));
    gtk_box_append(GTK_BOX(texts), album);
    gtk_box_append(GTK_BOX(texts), artist);
    gtk_box_append(GTK_BOX(root), texts);

    GtkWidget *side = vbox(sp::xs);
    gtk_widget_set_valign(side, GTK_ALIGN_CENTER);
    GtkWidget *length = label("", {"dim-label", "numeric", "caption"}, 1.0f);
    gtk_box_append(GTK_BOX(side), length);
    GtkWidget *marks = hbox(sp::s);
    gtk_widget_set_halign(marks, GTK_ALIGN_END);
    gtk_box_append(GTK_BOX(side), marks);
    gtk_box_append(GTK_BOX(root), side);
    GtkWidget *more = iconButton("view-more-horizontal-symbolic", "More", {"flat", "circular"});
    gtk_box_append(GTK_BOX(root), more);

    onClick(more, [held, more] { trackMenu(more, held->row); });
    onContextMenu(root, [held, root](double x, double y) {
        if (held->row && !jstr(held->row, "oid").empty())
            atPointer(root, x, y, [&] { trackMenu(root, held->row); });
    });
    onActivate(root, [held] { playTrack(held->row); });
    attachSet(root, [held, art, title, album, artist, length, marks](JsonObject *r) {
        held->set(r);
        coverSetKey(art, jstr(r, "image"));
        gtk_label_set_text(GTK_LABEL(title), jstr(r, "title").c_str());
        gtk_widget_set_tooltip_text(title, jstr(r, "title").c_str());
        auto line = [](GtkWidget *l, const char *lead, const std::string &name, const std::string &kind, const std::string &key) {
            if (name.empty()) {
                gtk_widget_set_visible(l, FALSE);
                return;
            }
            gtk_widget_set_visible(l, TRUE);
            linkLabelSet(l, std::string(lead) + (key.empty() ? esc(name) : "<a href=\"" + esc(href(kind, key)) + "\">" + esc(name) + "</a>"));
        };
        line(album, "on ", jstr(r, "album"), "album", jstr(r, "albumKey"));
        line(artist, "by ", jstr(r, "artist"), "artist", jstr(r, "artistKey"));
        gtk_label_set_text(GTK_LABEL(length), jstr(r, "length").c_str());
        clearChildren(marks);
        if (jbool(r, "explicit"))
            gtk_box_append(GTK_BOX(marks), explicitBadge());
        if (GtkWidget *m = sourceMarks(r))
            gtk_box_append(GTK_BOX(marks), m);
    });
    return root;
}

GtkWidget *cellMake(const std::string &kind, const std::string &service, int width)
{
    if (kind == "artists")
        return coverCell(true);
    if (kind == "playlists")
        return playlistCard(width, service == "tidal");
    if (kind == "mixes")
        return mixCard();
    if (kind == "genres" || kind == "moods")
        return genreTile(service, kind);
    if (kind == "tracks")
        return trackCellMake();
    return coverCell(false);
}

void cellSet(GtkWidget *cell, JsonObject *row)
{
    if (!cell)
        return;
    if (auto *fn = static_cast<SetFn *>(g_object_get_data(G_OBJECT(cell), "svc-set")))
        (*fn)(row);
}

// ============================================================================================
// shelf
// ============================================================================================
namespace {

struct ShelfCtx {
    Spec spec;
    Section sec;
    std::string id;
    GtkWidget *root = nullptr, *items = nullptr, *more = nullptr, *empty = nullptr, *spin = nullptr, *scroller = nullptr;
    std::vector<std::string> built;
    bool tracks = false;
    int limit = 24;

    GtkWidget *add(GtkWidget *cell) const
    {
        if (tracks)
            flowAppend(items, cell);
        else if (sec.grid)
            flowAppend(items, cell);
        else
            gtk_box_append(GTK_BOX(items), cell);
        return cell;
    }
    void clear() const { clearChildren(items); }
};

void updateMore(ShelfCtx *c)
{
    if (!c->more)
        return;
    Model *m = S().model(c->id);
    const int total = std::max(m->total, m->count());
    bool show;
    if (c->tracks) {
        show = total > 9;
    } else {
        bool overflow = false;
        if (c->scroller) {
            GtkAdjustment *adj = gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(c->scroller));
            overflow = gtk_adjustment_get_upper(adj) > gtk_adjustment_get_page_size(adj) + 1;
        }
        show = total > int(c->built.size()) || overflow;
    }
    gtk_widget_set_visible(c->more, show);
}

void fill(ShelfCtx *c)
{
    Model *m = S().model(c->id);
    const int want = c->sec.grid ? m->count() : std::min(m->count(), c->tracks ? 9 : c->limit);
    // Rows that changed under us (a refresh): start over.
    for (size_t i = 0; i < c->built.size(); ++i)
        if (int(i) >= m->count() || jstr(m->row(int(i)), "key") != c->built[i]) {
            c->clear();
            c->built.clear();
            break;
        }
    const std::string service = c->spec.service, kind = c->sec.kind;
    while (kind == "years" && int(c->built.size()) < want && m->row(int(c->built.size()))) {
        // nugs Browse: a decade's heading and a tile per year (opens the year's artists)
        JsonObject *r = m->row(int(c->built.size()));
        GtkWidget *dec = vbox(sp::s);
        gtk_box_append(GTK_BOX(dec), label(jstr(r, "title"), {"heading"}));
        GtkWidget *years = adw_wrap_box_new();
        adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(years), sp::s);
        adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(years), sp::s);
        JsonArray *ys = jarr(r, "years");
        for (guint i = 0; i < jlen(ys); ++i) {
            const std::string y = jstrAt(ys, i);
            GtkWidget *b = gtk_button_new_with_label(y.c_str());
            addClasses(b, {"pill"});
            gtk_widget_set_name(b, ("nugs-year-" + y).c_str());
            onClick(b, [y] { app().go("nugsyear", {{"year", y}}); });
            adw_wrap_box_append(ADW_WRAP_BOX(years), b);
        }
        gtk_box_append(GTK_BOX(dec), years);
        c->add(dec);
        c->built.push_back(jstr(r, "key"));
    }
    while (kind != "years" && int(c->built.size()) < want && m->row(int(c->built.size()))) {
        JsonObject *r = m->row(int(c->built.size()));
        GtkWidget *cell = cellMake(kind, service, kind == std::string("playlists") && !c->sec.grid ? 320 : 0);
        cellSet(cell, r);
        c->add(cell);
        c->built.push_back(jstr(r, "key"));
    }
    if (int(c->built.size()) < want)
        S().ensureRows(c->id, int(c->built.size()), want - int(c->built.size()));

    const bool has = m->count() > 0;
    const bool loading = !m->known || m->loading;
    gtk_widget_set_visible(c->root, !(c->sec.hideEmpty && !has));
    gtk_widget_set_visible(c->items, !c->built.empty() || (c->tracks && has));
    if (c->scroller)
        gtk_widget_set_visible(c->scroller, !c->built.empty());
    // SV-11: while the whole tab is still loading its one big spinner stands for the shelves' own
    bool tabSpin = false;
    for (GtkWidget *w = gtk_widget_get_parent(c->root); w && !tabSpin; w = gtk_widget_get_parent(w))
        tabSpin = g_object_get_data(G_OBJECT(w), "tab-spin-on") != nullptr;
    gtk_widget_set_visible(c->spin, !has && loading && !tabSpin);
    // Roon's lines: the shelf's own load failure (modelStatus: "Error loading content", "Failed to load aritists"), the empty
    // sentence, or what it says while it loads
    JsonObject *failure = jobj(S().propObj("modelStatus"), c->id.c_str());
    const bool failed = jbool(failure, "failed");
    const bool showEmpty = !has && !loading && c->sec.empty && *c->sec.empty;
    const bool showLoading = !has && loading && c->sec.loading && *c->sec.loading;
    if (c->empty) {
        const std::string text = failed ? (jstr(failure, "text").empty() ? std::string("Error loading content") : jstr(failure, "text"))
                                 : showLoading ? std::string(c->sec.loading) : std::string(c->sec.empty);
        gtk_label_set_text(GTK_LABEL(c->empty), text.c_str());
        gtk_widget_set_visible(c->empty, failed || showEmpty || showLoading);
    }
    if (failed) {
        gtk_widget_set_visible(c->spin, FALSE);
        gtk_widget_set_visible(c->root, TRUE);
    }
    updateMore(c);
    // My TIDAL collection shows everything: the next page follows this one.
    if (c->sec.grid && m->count() < m->total && !m->loading)
        S().call("shelf", c->spec.call(true));
}

GtkWidget *flow(int minPerLine, int maxPerLine, bool homogeneous)
{
    GtkWidget *fb = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(fb), GTK_SELECTION_NONE);
    gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(fb), homogeneous);
    gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(fb), minPerLine);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(fb), maxPerLine);
    gtk_flow_box_set_activate_on_single_click(GTK_FLOW_BOX(fb), FALSE);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(fb), sp::l);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(fb), sp::l);
    gtk_widget_set_valign(fb, GTK_ALIGN_START);
    return fb;
}

} // namespace

GtkWidget *shelfFor(const Spec &specIn, const Section &sec)
{
    css();
    auto *c = new ShelfCtx;
    c->spec = specIn;
    c->sec = sec;
    c->id = specIn.modelId();
    c->tracks = std::string(sec.kind) == "tracks" && !sec.grid;
    const std::string kind = sec.kind;
    const bool chips = kind == "genres" || kind == "moods";
    Spec moreSpec = specIn;
    moreSpec.kind = sec.kind;
    if (moreSpec.title.empty())
        moreSpec.title = sec.title;
    auto openThisMore = [moreSpec] { openMore(moreSpec); };

    if (c->tracks) {
        c->root = vbox(sp::m);
        c->more = gtk_button_new_with_label("More");
        gtk_widget_add_css_class(c->more, "flat");
        gtk_widget_set_valign(c->more, GTK_ALIGN_CENTER);
        onClick(c->more, openThisMore);
        gtk_box_append(GTK_BOX(c->root), sectionHeader(sec.title, c->more));
        c->items = flow(1, 3, true);
        gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(c->items), sp::xs);
        gtk_box_append(GTK_BOX(c->root), c->items);
    } else if (sec.grid) {
        c->root = vbox(sp::m);
        gtk_box_append(GTK_BOX(c->root), sectionHeader(sec.title));
        c->items = flow(2, 14, false);
        gtk_box_append(GTK_BOX(c->root), c->items);
    } else {
        Shelf sh = shelf(sec.title, chips ? std::function<void()>() : std::function<void()>(openThisMore));
        c->root = sh.root;
        c->items = sh.row;
        c->more = sh.more;
        c->scroller = gtk_widget_get_ancestor(sh.row, GTK_TYPE_SCROLLED_WINDOW);
        // Cover, date, a two-line title, artist and format line: the row measures a line short otherwise.
        if (kind == "albums")
            gtk_widget_set_size_request(sh.row, -1, 282);
        if (c->more)
            gtk_widget_set_visible(c->more, FALSE);
        // The arrows are the header's third child (title, spacer, arrows, More).
        if (GtkWidget *title = gtk_widget_get_first_child(sh.header))
            if (GtkWidget *spacerW = gtk_widget_get_next_sibling(title))
                if (GtkWidget *arrows = gtk_widget_get_next_sibling(spacerW)) {
                    arrowBoxes().insert(arrows);
                    g_object_set_data(G_OBJECT(arrows), "shelf-scroller", c->scroller);
                    onDestroy(arrows, [arrows] { arrowBoxes().erase(arrows); });
                    applyCompact(arrows);
                }
        if (c->scroller) {
            GtkAdjustment *adj = gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(c->scroller));
            on(adj, "changed", [c] { updateMore(c); });
        }
    }
    c->empty = label("", {"dim-label", "heading", "shelf-empty"}, 0.5f);   // a shelf with nothing in it: a quiet tonal card, not a bare line
    gtk_widget_set_margin_top(c->empty, sp::m);
    gtk_widget_set_margin_bottom(c->empty, sp::m);
    gtk_widget_set_visible(c->empty, FALSE);
    gtk_box_append(GTK_BOX(c->root), c->empty);
    c->spin = adw_spinner_new();
    gtk_widget_set_size_request(c->spin, 32, 32);
    gtk_widget_set_halign(c->spin, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_top(c->spin, sp::l);
    gtk_widget_set_margin_bottom(c->spin, sp::l);
    gtk_box_append(GTK_BOX(c->root), c->spin);
    g_object_set_data_full(G_OBJECT(c->root), "shelf-ctx", c, +[](gpointer p) { delete static_cast<ShelfCtx *>(p); });

    S().watchModel(c->root, c->id, [c](const ModelChange &) { fill(c); });
    S().watch(c->root, "modelStatus", [c] { fill(c); }, false);
    S().call("shelf", c->spec.call(false));
    fill(c);
    return c->root;
}

} // namespace loom::gtk::svc
