// One playlist (Roon's playlist page): mosaic, title, "181 Tracks | 12 hours", Play now split,
// Improve (editable playlists) and ⋯, then the track table: play / now playing, cover, Track,
// Length, Artist, Album with a column chooser. Rows play from there; their ⋯ has Remove from playlist.
#include "pages.h"
#include "../arc.h"
#include "../spacing.h"
#include "detail_more.h"

#include "../menus.h"
#include "../selection.h"
#include "lists.h"
#include "table.h"

#include <algorithm>
#include <memory>
#include <set>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

struct ColDef {
    const char *id, *menu;
    bool defaultOn;
};
// Roon's table: Track is always there; the rest can be switched off.
// (Roon's playlist_spreadsheet_menu order: Track name, Length, Album artist, Artist, Composer, Album, Release date, Date added,
// Dynamic range, Format, Plays, Last played, Path; the number column is Loom's.)
const ColDef kCols[] = {{"number", "#", false},          {"length", "Length", true},       {"albumArtist", "Album artist", false}, {"artist", "Artist", true},
                        {"composer", "Composer", false}, {"album", "Album", true},         {"year", "Release date", false},        {"dateAdded", "Date added", false},
                        {"dynamicRange", "Dynamic range", false}, {"format", "Format", false}, {"plays", "Plays", false},          {"lastPlayed", "Last played", false},
                        {"path", "Path", false}};

std::set<std::string> loadColumns()
{
    std::set<std::string> on;
    GKeyFile *kf = app().state;
    gsize n = 0;
    gchar **v = kf && g_key_file_has_key(kf, "playlist", "columns", nullptr) ? g_key_file_get_string_list(kf, "playlist", "columns", &n, nullptr) : nullptr;
    if (v) {
        for (gsize i = 0; i < n; ++i)
            on.insert(v[i]);
        g_strfreev(v);
        return on;
    }
    for (const ColDef &c : kCols)
        if (c.defaultOn)
            on.insert(c.id);
    return on;
}

void saveColumns(const std::set<std::string> &on)
{
    GKeyFile *kf = app().state;
    if (!kf)
        return;
    std::vector<const char *> v;
    for (const std::string &s : on)
        v.push_back(s.c_str());
    g_key_file_set_string_list(kf, "playlist", "columns", v.data(), v.size());
    app().saveState();
}

// Roon's playlist_details_format_length: "1 second" ... "N seconds", "N minutes", "N hours", "N days" (rounded up).
std::string lengthWords(double seconds)
{
    const gint64 s = gint64(std::llround(seconds));
    auto plural = [](gint64 n, const char *unit) { return std::to_string(n) + " " + unit + (n == 1 ? "" : "s"); };
    if (s <= 0)
        return {};
    if (s < 60)
        return plural(s, "second");
    if (s < 3600)
        return plural((s + 59) / 60, "minute");
    if (s < 86400)
        return plural((s + 3599) / 3600, "hour");
    return plural((s + 86399) / 86400, "day");
}

// "181 Tracks | 12 hours" (Roon's page): "N of M Tracks" while the list is filtered (shown >= 0), the length in words.
std::string headline(JsonObject *info, gint64 shown = -1)
{
    const gint64 n = jhas(info, "tracks") ? jint(info, "tracks", 0) : jint(info, "count", 0);
    std::string out = (shown >= 0 && shown != n ? std::to_string(shown) + " of " + std::to_string(n) : std::to_string(n)) + (n == 1 ? " Track" : " Tracks");
    std::string len = jhas(info, "length") ? lengthWords(jnum(info, "length")) : std::string();
    if (len.empty()) {   // the Core's "181 tracks, 12 hours" subtitle
        const std::string sub = jstr(info, "subtitle");
        const size_t comma = sub.find(", ");
        if (comma != std::string::npos)
            len = sub.substr(comma + 2);
    }
    if (!len.empty())
        out += " | " + len;
    return out;
}

// The row's artist line without the "12. " position the Core puts in front.
std::vector<std::string> splitWords(const std::string &text)
{
    std::vector<std::string> out;
    std::string cur;
    for (char c : text) {
        if (c == ' ' || c == '\t') {
            if (!cur.empty())
                out.push_back(cur);
            cur.clear();
        } else {
            cur += c;
        }
    }
    if (!cur.empty())
        out.push_back(cur);
    return out;
}

std::string artistOf(JsonObject *r)
{
    std::string s = jstr(r, "subtitle");
    size_t i = 0;
    while (i < s.size() && g_ascii_isdigit(s[i]))
        ++i;
    if (i > 0 && i + 1 < s.size() && s[i] == '.' && s[i + 1] == ' ')
        s = s.substr(i + 2);
    return s;
}

std::string albumOf(JsonObject *r) { return jstr(r, "albumTitle").empty() ? jstr(r, "detail") : jstr(r, "albumTitle"); }

GtkWidget *clipped(GtkWidget *l)
{
    gtk_label_set_wrap(GTK_LABEL(l), FALSE);
    gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(l), 1);
    gtk_widget_set_hexpand(l, TRUE);
    return l;
}

struct Pp {
    Page p;
    std::string oid;
    Table table;
    GtkWidget *hero = nullptr, *stack = nullptr, *errorPage = nullptr;
    std::shared_ptr<bool> narrow = std::make_shared<bool>(false);
    bool reorderable = false;
    bool filtering = false;   // a text filter is on: rows can't be dragged to a place in a part of the list
    gint64 shown = -1;        // rows left by the filter or "Only show duplicates" (the header's "N of M Tracks"); -1: all
    std::set<std::string> columns;
    GtkWidget *moreBtn = nullptr, *improveBtn = nullptr;
    Selection sel;   // Roon's selection bar on a playlist's page: Play, ⋯, Remove (items are keyed by their PlaylistItem, a track can be there twice)
};

std::vector<TableColumn> playlistColumns(Pp *s)
{
    std::vector<TableColumn> cols;
    cols.push_back({"drag", "", 36, false, false, [] {
        auto *c = new TableCell;
        GtkWidget *img = gtk_image_new_from_icon_name("list-drag-handle-symbolic");
        gtk_widget_add_css_class(img, "dim-label");
        gtk_widget_set_valign(img, GTK_ALIGN_CENTER);
        gtk_widget_set_halign(img, GTK_ALIGN_CENTER);
        gtk_widget_set_size_request(img, 28, 28);
        gtk_widget_set_tooltip_text(img, "Drag to reorder");
        c->root = img;
        GtkDragSource *drag = gtk_drag_source_new();
        gtk_drag_source_set_actions(drag, GDK_ACTION_MOVE);
        g_signal_connect(drag, "prepare", cb(+[](GtkDragSource *, double, double, gpointer ud) -> GdkContentProvider * {
            auto *c = static_cast<TableCell *>(ud);
            const std::string key = c->row ? jstr(c->row, "key") : std::string();
            if (key.empty())
                return nullptr;
            GValue v = G_VALUE_INIT;
            g_value_init(&v, G_TYPE_STRING);
            g_value_set_string(&v, key.c_str());
            GdkContentProvider *cp = gdk_content_provider_new_for_value(&v);
            g_value_unset(&v);
            return cp;
        }), c);
        gtk_widget_add_controller(img, GTK_EVENT_CONTROLLER(drag));
        GtkDropTarget *drop = gtk_drop_target_new(G_TYPE_STRING, GDK_ACTION_MOVE);
        g_signal_connect(drop, "drop", cb(+[](GtkDropTarget *, const GValue *value, double, double, gpointer ud) -> gboolean {
            auto *c = static_cast<TableCell *>(ud);
            const char *from = g_value_get_string(value);
            const std::string to = c->row ? jstr(c->row, "key") : std::string();
            if (!from || to.empty() || to == from)
                return FALSE;
            S().call("movePlaylistItem", J{{"item", from}, {"on", to}});
            return TRUE;
        }), c);
        gtk_widget_add_controller(img, GTK_EVENT_CONTROLLER(drop));
        return c;
    }});
    cols.push_back({"play", "", 56, false, false, [s] {   // the play button and a theme's cell padding (52 left stock libadwaita a pixel short: "needs at least 40")
        auto *c = new TableCell;
        // the check box of selection mode leads the first visible column (hidden until it is on)
        GtkWidget *lead = hbox(0);
        GtkWidget *check = gtk_check_button_new();
        addClasses(check, {"selection-mode"});
        gtk_widget_set_valign(check, GTK_ALIGN_CENTER);
        gtk_widget_set_name(check, "row-check");
        gtk_widget_set_visible(check, s->sel.on());
        g_object_set_data(G_OBJECT(check), "sel-follows-mode", GINT_TO_POINTER(1));
        auto id = std::make_shared<std::string>();
        s->sel.attach(check, [id] { return *id; });
        gtk_box_append(GTK_BOX(lead), check);
        GtkWidget *st = gtk_stack_new();
        gtk_widget_set_valign(st, GTK_ALIGN_CENTER);
        gtk_widget_set_halign(st, GTK_ALIGN_CENTER);
        GtkWidget *b = iconButton("media-playback-start-symbolic", "Play from here", {"flat", "circular"});
        gtk_stack_add_named(GTK_STACK(st), b, "idle");
        GtkWidget *bars = nowPlayingBars();
        gtk_widget_set_halign(bars, GTK_ALIGN_CENTER);
        gtk_stack_add_named(GTK_STACK(st), bars, "playing");
        gtk_box_append(GTK_BOX(lead), st);
        c->root = lead;
        onClick(b, [c] {
            if (c->row)
                S().call("playPlaylist", J{{"how", "now"}, {"from", jstr(c->row, "key")}, {"playlist", ""}});
        });
        auto update = [c, st] {
            const bool np = c->row && isNowPlaying(jstr(c->row, "trackKey"));
            gtk_stack_set_visible_child_name(GTK_STACK(st), np ? "playing" : "idle");
        };
        c->bind = [update, s, id, check](JsonObject *r, guint) {
            *id = jstr(r, "key");
            gtk_widget_set_sensitive(check, !id->empty());
            s->sel.syncCheck(check);
            update();
        };
        c->refresh = update;
        return c;
    }});
    cols.push_back({"number", "#", 52, false, false, [] {
        auto *c = new TableCell;
        GtkWidget *l = label("", {"dim-label", "numeric"}, 1.0f);
        gtk_widget_set_margin_end(l, sp::m);
        c->root = l;
        c->bind = [l](JsonObject *, guint pos) { gtk_label_set_text(GTK_LABEL(l), std::to_string(pos + 1).c_str()); };
        return c;
    }});
    cols.push_back({"art", "", 60, false, false, [] {
        auto *c = new TableCell;
        GtkWidget *art = cover("", 40, CoverShape::Square, "audio-x-generic-symbolic");
        gtk_widget_set_margin_top(art, sp::s);
        gtk_widget_set_margin_bottom(art, sp::s);
        c->root = art;
        c->bind = [art](JsonObject *r, guint) { coverSetKey(art, jstr(r, "image")); };
        return c;
    }});
    auto narrow = s->narrow;
    cols.push_back({"title", "Track", 0, true, false, [narrow] {
        auto *c = new TableCell;
        GtkWidget *box = vbox(sp::xs);
        gtk_widget_set_valign(box, GTK_ALIGN_CENTER);
        GtkWidget *title = clipped(label(""));
        GtkWidget *sub = clipped(label("", {"dim-label", "caption"}));
        gtk_box_append(GTK_BOX(box), title);
        gtk_box_append(GTK_BOX(box), sub);
        c->root = box;
        GtkDropTarget *drop = gtk_drop_target_new(G_TYPE_STRING, GDK_ACTION_MOVE);
        g_signal_connect(drop, "drop", cb(+[](GtkDropTarget *, const GValue *value, double, double, gpointer ud) -> gboolean {
            auto *c = static_cast<TableCell *>(ud);
            const char *from = g_value_get_string(value);
            const std::string to = c->row ? jstr(c->row, "key") : std::string();
            if (!from || to.empty() || to == from)
                return FALSE;
            S().call("movePlaylistItem", J{{"item", from}, {"on", to}});
            return TRUE;
        }), c);
        gtk_widget_add_controller(box, GTK_EVENT_CONTROLLER(drop));
        auto update = [c, title, sub, narrow] {
            JsonObject *r = c->row;
            const bool np = r && isNowPlaying(jstr(r, "trackKey"));
            if (np)
                gtk_widget_add_css_class(title, "accent");
            else
                gtk_widget_remove_css_class(title, "accent");
            const std::string a = artistOf(r), b = albumOf(r);
            const std::string s = a.empty() ? b : b.empty() ? a : a + " · " + b;
            gtk_label_set_text(GTK_LABEL(sub), s.c_str());
            gtk_widget_set_visible(sub, *narrow && !s.empty());
        };
        c->bind = [title, update](JsonObject *r, guint) {
            gtk_label_set_text(GTK_LABEL(title), jstr(r, "title").c_str());
            update();
        };
        c->refresh = update;
        return c;
    }});
    cols.push_back({"length", "Length", 80, false, false, [] {
        auto *c = new TableCell;
        GtkWidget *l = label("", {"dim-label", "numeric"}, 1.0f);
        gtk_widget_set_margin_end(l, sp::m);
        c->root = l;
        c->bind = [l](JsonObject *r, guint) { gtk_label_set_text(GTK_LABEL(l), jstr(r, "trailing").c_str()); };
        return c;
    }});
    // the spreadsheet columns the playlist rows carry (albumArtist, composer, dateAdded, dynamicRange, format, plays, lastPlayed, path)
    auto textCol = [&cols](const char *id, const char *title, int width, const char *key) {
        cols.push_back({id, title, width, width == 0, false, [key] {
            auto *c = new TableCell;
            GtkWidget *l = clipped(label("", {"dim-label"}));
            c->root = l;
            c->bind = [l, key](JsonObject *r, guint) {
                const std::string v = jstr(r, key);
                gtk_label_set_text(GTK_LABEL(l), v.c_str());
                gtk_widget_set_tooltip_text(l, v.c_str());
            };
            return c;
        }});
    };
    textCol("albumArtist", "Album artist", 0, "albumArtist");
    cols.push_back({"artist", "Artist", 0, true, false, [] {
        auto *c = new TableCell;
        GtkWidget *l = clipped(linkLabel("", {"dim-label"}));
        c->root = l;
        c->bind = [l](JsonObject *r, guint) {
            const std::string a = artistOf(r);
            // The row carries no artist key: the name opens a search for it.
            const std::string key = jstr(r, "artistKey");
            linkLabelSet(l, a.empty() ? "" : "<a href=\"" + esc(key.empty() ? href("search", a) : href("artist", key)) + "\">" + esc(a) + "</a>");
        };
        return c;
    }});
    cols.push_back({"album", "Album", 0, true, false, [] {
        auto *c = new TableCell;
        GtkWidget *l = clipped(linkLabel("", {"dim-label"}));
        c->root = l;
        c->bind = [l](JsonObject *r, guint) {
            const std::string a = albumOf(r), key = jstr(r, "albumKey");
            linkLabelSet(l, a.empty() ? "" : key.empty() ? esc(a) : "<a href=\"" + esc(href("album", key)) + "\">" + esc(a) + "</a>");
        };
        return c;
    }});
    textCol("composer", "Composer", 0, "composer");
    cols.push_back({"year", "Release date", 100, false, false, [] {
        auto *c = new TableCell;
        GtkWidget *l = label("", {"dim-label", "numeric"});
        c->root = l;
        c->bind = [l](JsonObject *r, guint) { gtk_label_set_text(GTK_LABEL(l), jstr(r, "date").c_str()); };
        return c;
    }});
    textCol("dateAdded", "Date added", 110, "dateAdded");
    textCol("dynamicRange", "Dynamic range", 110, "dynamicRange");
    textCol("format", "Format", 110, "format");
    textCol("plays", "Plays", 70, "plays");
    textCol("lastPlayed", "Last played", 120, "lastPlayed");
    textCol("path", "Path", 0, "path");
    cols.push_back({"more", "", 56, false, false, [] {
        auto *c = new TableCell;
        GtkWidget *b = iconButton("view-more-horizontal-symbolic", "More", {"flat", "circular"});
        c->root = b;
        onClick(b, [c, b] {
            JsonObject *r = c->row;
            if (!r)
                return;
            openItemMenu(b, "track", jstr(r, "oid"),
                         J{{"context", "playlistItem"}, {"playlistItem", jstr(r, "key")}, {"title", jstr(r, "title")}, {"subtitle", artistOf(r)},
                           {"image", jstr(r, "image")}, {"albumKey", jstr(r, "albumKey")}});
        });
        return c;
    }});
    return cols;
}

void applyColumns(Pp *s)
{
    const bool n = *s->narrow;
    tableSetVisible(s->table, "drag", s->reorderable && !s->filtering);   // DT-123: the phone layout keeps the drag handle
    for (const ColDef &c : kCols)
        tableSetVisible(s->table, c.id, !n && s->columns.count(c.id));
    tableSetVisible(s->table, "art", true);
}

// The badge count, or the categories' sum when the Core's badge lags behind them.
gint64 improveTotal(JsonObject *im)
{
    gint64 sum = 0;
    for (const char *f : {"unavailable", "quality", "duplicates", "library"})
        sum += jint(im, f, 0);
    return std::max(jint(im, "total", 0), sum);
}

// --- Improve ---------------------------------------------------------------------------------
void improveDialog(const std::string &oid)
{
    struct Cat {
        const char *icon, *title, *field, *zero;
    };
    static const Cat cats[] = {
        {"dialog-warning-symbolic", "Unavailable tracks", "unavailable", "0 missing tracks found"},
        {"software-update-available-symbolic", "Upgrade quality", "quality", "0 quality upgrades found"},
        {"edit-copy-symbolic", "Remove duplicates", "duplicates", "0 duplicate tracks found"},
        {"folder-music-symbolic", "Match to library", "library", "0 tracks matched to your library"},
    };
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "Improve playlist");
    adw_dialog_set_content_width(d, 460);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hdr = adw_header_bar_new();
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
    GtkWidget *done = gtk_button_new_with_label("Done");
    gtk_widget_add_css_class(done, "suggested-action");
    adw_header_bar_pack_end(ADW_HEADER_BAR(hdr), done);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hdr);
    GtkWidget *body = vbox(sp::l);
    setMargins(body, sp::m, sp::xl, sp::xl, sp::xl);
    GtkWidget *intro = label("", {}, 0.0f);
    gtk_label_set_wrap(GTK_LABEL(intro), TRUE);
    gtk_box_append(GTK_BOX(body), intro);
    GtkWidget *list = boxedList();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_NONE);
    struct RowW {
        GtkWidget *row, *icon, *count;
        const Cat *cat;
    };
    auto *rows = new std::vector<RowW>;
    for (const Cat &c : cats) {
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), c.title);
        GtkWidget *icon = gtk_image_new_from_icon_name(c.icon);
        adw_action_row_add_prefix(ADW_ACTION_ROW(row), icon);
        GtkWidget *count = label("0", {"numeric", "caption-heading"});
        gtk_widget_set_valign(count, GTK_ALIGN_CENTER);
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), count);
        gtk_widget_set_name(row, (std::string("improver-row-") + c.field).c_str());
        // choosing a row starts the improver overlay (DT-114) for this playlist
        const std::string overlayLabel = std::string(c.field) == "unavailable" ? "Missing track found" : std::string(c.field) == "quality" ? "Upgrade quality"
                                       : std::string(c.field) == "duplicates" ? "Duplicate track will be removed" : "Matched to library";
        on(row, "activated", [oid, overlayLabel] { openImproverOverlay(oid, overlayLabel); });
        gtk_list_box_append(GTK_LIST_BOX(list), row);
        rows->push_back({row, icon, count, &c});
    }
    gtk_box_append(GTK_BOX(body), list);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), body);
    adw_dialog_set_child(d, tv);
    g_object_set_data_full(G_OBJECT(d), "rows", rows, +[](gpointer p) { delete static_cast<std::vector<RowW> *>(p); });

    auto update = [oid, intro, rows] {
        JsonObject *im = S().propObj("playlistImprover");
        if (!im || jstr(im, "oid") != oid)
            return;
        JsonObject *info = S().propObj("playlistInfo");
        const std::string name = jstr(info, "title").empty() ? "playlist" : jstr(info, "title");
        const gint64 total = improveTotal(im);
        const std::string text = jbool(im, "loading") ? "Checking " + name + "…"
                               : jbool(im, "failed") ? "Roon couldn't look for improvements."
                               : total > 0 ? std::to_string(total) + (total == 1 ? " improvement" : " improvements") + " available for " + name + "."
                                           : "No improvements needed right now.";
        gtk_label_set_text(GTK_LABEL(intro), text.c_str());
        for (const RowW &r : *rows) {
            const gint64 n = jint(im, r.cat->field, 0);
            // Roon's per-row sentences: "1 missing track found", "N quality upgrades found", "N duplicate tracks found", "N tracks matched to your library"
            const std::string f = r.cat->field, c = std::to_string(n);
            const std::string line = n <= 0 ? std::string(r.cat->zero)
                                   : f == "unavailable" ? c + (n == 1 ? " missing track found" : " missing tracks found")
                                   : f == "quality" ? c + (n == 1 ? " quality upgrade found" : " quality upgrades found")
                                   : f == "duplicates" ? c + (n == 1 ? " duplicate track found" : " duplicate tracks found")
                                   : c + (n == 1 ? " track matched to your library" : " tracks matched to your library");
            adw_action_row_set_subtitle(ADW_ACTION_ROW(r.row), line.c_str());
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(r.row), n > 0);   // enabled only when there is something
            gtk_label_set_text(GTK_LABEL(r.count), std::to_string(n).c_str());
            if (n > 0) {
                gtk_widget_add_css_class(r.icon, "accent");
                gtk_widget_add_css_class(r.count, "accent");
            } else {
                gtk_widget_remove_css_class(r.icon, "accent");
                gtk_widget_remove_css_class(r.count, "accent");
                gtk_widget_add_css_class(r.count, "dim-label");
            }
        }
    };
    S().watch(d, "playlistImprover", update);
    onClick(done, [d] { adw_dialog_close(d); });
    on(d, "closed", [oid] { S().call("releasePlaylistImprover", J{{"oid", oid}}); });
    S().call("loadPlaylistImprover", J{{"oid", oid}});
    app().present(d);
}

// --- hero ------------------------------------------------------------------------------------
void renderHero(Pp *s)
{
    JsonObject *info = S().propObj("playlistInfo");
    if (!info || jstr(info, "oid") != s->oid)
        return;
    JsonObject *row = playlistRow(s->oid);
    const bool narrow = *s->narrow;
    const std::string title = jstr(info, "title"), image = jstr(row, "image");
    s->p.setTitle(title);
    clearChildren(s->hero);
    GtkWidget *top = hbox(narrow ? sp::m : sp::xl);
    GtkWidget *art = cover(image, narrow ? 96 : 160, CoverShape::Square, jbool(info, "smart") ? "loom-playlist-smart-symbolic" : "loom-playlist-symbolic",
                           narrow ? "small" : "large");
    gtk_box_append(GTK_BOX(top), art);
    // the playlist image Roon shows (playlistExtras.cover: the custom image, else the mosaic) once it is known, so an image added, changed or
    // removed with "Playlist image" shows here at once (the row's image comes from the playlist list)
    S().watch(art, "playlistExtras", [art, oid = s->oid] {
        JsonObject *ex = S().propObj("playlistExtras");
        if (jstr(ex, "oid") == oid && !jstr(ex, "cover").empty())
            coverSetKey(art, jstr(ex, "cover"));
    });
    GtkWidget *info_ = vbox(sp::s);
    gtk_widget_set_valign(info_, GTK_ALIGN_END);
    gtk_widget_set_hexpand(info_, TRUE);
    GtkWidget *t = label(title, {narrow ? "title-2" : "hero-title"});
    gtk_label_set_wrap(GTK_LABEL(t), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(t), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_lines(GTK_LABEL(t), 3);
    gtk_label_set_ellipsize(GTK_LABEL(t), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(t), 1);
    gtk_box_append(GTK_BOX(info_), t);
    {
        // the service (TIDAL / Qobuz / iTunes) or the owner's mark in front, then "N Tracks | length"
        JsonObject *ex = S().propObj("playlistExtras");
        const gint64 type = jstr(ex, "oid") == s->oid ? jint(ex, "type", 0) : 0;
        GtkWidget *meta = hbox(sp::s);
        if (type == 10) {
            GtkWidget *ic = gtk_image_new_from_icon_name("loom-tidal-symbolic");
            gtk_widget_add_css_class(ic, "dim-label");
            gtk_box_append(GTK_BOX(meta), ic);
            gtk_box_append(GTK_BOX(meta), label("TIDAL", {"dim-label", "heading"}));
        } else if (type == 12 || type == 1) {
            gtk_box_append(GTK_BOX(meta), label(type == 12 ? "Qobuz" : "iTunes", {"dim-label", "heading"}));
        } else if (row && !jstr(row, "owner").empty()) {
            GtkWidget *ic = gtk_image_new_from_icon_name("avatar-default-symbolic");
            gtk_widget_add_css_class(ic, "dim-label");
            std::string who = jstr(row, "owner");   // the profile's name, not its oid
            JsonArray *profiles = S().propArr("profiles");
            for (guint i = 0; i < jlen(profiles); ++i)
                if (jstr(jat(profiles, i), "oid") == who)
                    who = jstr(jat(profiles, i), "name");
            gtk_widget_set_tooltip_text(ic, who.c_str());
            gtk_box_append(GTK_BOX(meta), ic);
        }
        // "Only show duplicates" narrows the rows too: N of M
        gint64 shownNow = s->shown;
        if (shownNow < 0 && jbool(info, "onlyDuplicates"))
            shownNow = gint64(jlen(S().propArr("playlistRows")));
        GtkWidget *count = label(headline(info, shownNow), {"dim-label"});
        gtk_widget_set_name(count, "playlist-headline");
        gtk_box_append(GTK_BOX(meta), count);
        gtk_box_append(GTK_BOX(info_), meta);
    }

    GtkWidget *buttons = adw_wrap_box_new();
    adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(buttons), sp::s);
    adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(buttons), sp::s);
    gtk_widget_set_margin_top(buttons, sp::s);
    adw_wrap_box_append(ADW_WRAP_BOX(buttons), playSplit("playlist", [](const std::string &how) {
        S().call("playPlaylist", J{{"how", how}, {"from", ""}, {"playlist", ""}});
    }));
    s->improveBtn = nullptr;
    if (jbool(info, "editable") && !jbool(info, "smart") && S().feature("playlistTools")) {
        const gint64 n = improveTotal(S().propObj("playlistImprover"));
        GtkWidget *b = gtk_button_new();
        GtkWidget *bc = adw_button_content_new();
        adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(bc), "loom-improve-symbolic");
        adw_button_content_set_label(ADW_BUTTON_CONTENT(bc), n > 0 ? ("Improve (" + std::to_string(n) + ")").c_str() : "Improve");
        gtk_button_set_child(GTK_BUTTON(b), bc);
        gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
        gtk_widget_set_tooltip_text(b, "Click to view improvements");
        const std::string oid = s->oid;
        onClick(b, [oid] { improveDialog(oid); });
        adw_wrap_box_append(ADW_WRAP_BOX(buttons), b);
        s->improveBtn = b;
    }
    const std::string oid = s->oid;
    if (arc::active())
        adw_wrap_box_append(ADW_WRAP_BOX(buttons), arc::downloadButton("playlist", oid, jbool(info, "downloadable")));
    GtkWidget *more = iconButton("view-more-symbolic", "More", {"circular"});
    J hint{{"title", title}, {"subtitle", jstr(info, "subtitle")}, {"image", image}};
    onClick(more, [more, oid, hint] { openItemMenu(more, "playlist", oid, hint); });
    adw_wrap_box_append(ADW_WRAP_BOX(buttons), more);
    s->moreBtn = more;
    if (narrow) {
        gtk_box_append(GTK_BOX(top), info_);
        gtk_box_append(GTK_BOX(s->hero), top);
        gtk_box_append(GTK_BOX(s->hero), buttons);
    } else {
        gtk_box_append(GTK_BOX(info_), buttons);
        gtk_box_append(GTK_BOX(top), info_);
        gtk_box_append(GTK_BOX(s->hero), top);
    }
    // Roon's playlist extras: the custom cover, the folder link, the read-only note, the curated texts, the smart Focus
    gtk_box_append(GTK_BOX(s->hero), playlistHeaderExtras(s->oid));
}

void updateState(Pp *s)
{
    JsonObject *info = S().propObj("playlistInfo");
    Model *m = S().model("list:playlist");
    const bool mine = info && jstr(info, "oid") == s->oid;
    // DT-107: Roon's load failed / deleted states (playlistInfo.status Error | Deleted with statusText)
    const std::string status = mine ? jstr(info, "status") : std::string();
    const bool failed = status == "Error" || status == "Deleted";
    if (failed && s->errorPage) {
        adw_status_page_set_title(ADW_STATUS_PAGE(s->errorPage), jstr(info, "statusText").empty() ? status.c_str() : jstr(info, "statusText").c_str());
        adw_status_page_set_icon_name(ADW_STATUS_PAGE(s->errorPage), status == "Deleted" ? "user-trash-symbolic" : "dialog-warning-symbolic");
    }
    const char *st = failed ? "error" : !mine ? "loading" : m->count() > 0 ? "content" : jint(info, "tracks", 0) == 0 ? "empty" : "loading";
    stateSet(s->stack, st);
}

GtkWidget *columnChooser(Pp *s)
{
    GtkWidget *mb = gtk_menu_button_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(mb), "emblem-system-symbolic");
    gtk_widget_set_tooltip_text(mb, "Columns");
    GtkWidget *pop = gtk_popover_new();
    GtkWidget *box = vbox(sp::xs);
    setMargins(box, sp::s);
    GtkWidget *head = label("Columns", {"heading"});
    setMargins(head, sp::xs, sp::s, sp::s, sp::s);
    gtk_box_append(GTK_BOX(box), head);
    GtkWidget *track = gtk_check_button_new_with_label("Track");
    gtk_check_button_set_active(GTK_CHECK_BUTTON(track), TRUE);
    gtk_widget_set_sensitive(track, FALSE);
    gtk_box_append(GTK_BOX(box), track);
    for (const ColDef &c : kCols) {
        GtkWidget *cb = gtk_check_button_new_with_label(c.menu);
        gtk_check_button_set_active(GTK_CHECK_BUTTON(cb), s->columns.count(c.id) > 0);
        const std::string id = c.id;
        on(cb, "toggled", [s, cb, id] {
            if (gtk_check_button_get_active(GTK_CHECK_BUTTON(cb)))
                s->columns.insert(id);
            else
                s->columns.erase(id);
            saveColumns(s->columns);
            applyColumns(s);
        });
        gtk_box_append(GTK_BOX(box), cb);
    }
    GtkWidget *restore = gtk_button_new_with_label("Restore Defaults");
    gtk_widget_add_css_class(restore, "flat");
    gtk_widget_set_margin_top(restore, sp::s);
    gtk_box_append(GTK_BOX(box), restore);
    GtkWidget *boxp = box;
    onClick(restore, [s, boxp] {
        s->columns.clear();
        for (const ColDef &c : kCols)
            if (c.defaultOn)
                s->columns.insert(c.id);
        saveColumns(s->columns);
        applyColumns(s);
        int i = 0;
        for (GtkWidget *w = gtk_widget_get_first_child(boxp); w; w = gtk_widget_get_next_sibling(w), ++i)
            if (GTK_IS_CHECK_BUTTON(w) && i >= 2 && i - 2 < int(std::size(kCols)))
                gtk_check_button_set_active(GTK_CHECK_BUTTON(w), s->columns.count(kCols[i - 2].id) > 0);
    });
    // "Only show duplicates": openPlaylist {oid, onlyDuplicates} (Roon's PlaylistItemQueryCriteria RequireDuplicates)
    GtkWidget *dup = gtk_check_button_new_with_label("Only show duplicates");
    gtk_widget_set_name(dup, "playlist-only-duplicates");
    gtk_check_button_set_active(GTK_CHECK_BUTTON(dup), jbool(S().propObj("playlistInfo"), "onlyDuplicates"));
    on(dup, "toggled", [s, dup] { S().call("openPlaylist", J{{"oid", s->oid}, {"onlyDuplicates", bool(gtk_check_button_get_active(GTK_CHECK_BUTTON(dup)))}}); });
    gtk_box_append(GTK_BOX(box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
    gtk_box_append(GTK_BOX(box), dup);
    gtk_popover_set_child(GTK_POPOVER(pop), box);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), pop);
    if (!app().shot.out.empty())
        pageShotHooks()["columns"] = [mb, pop] {
            gtk_menu_button_popup(GTK_MENU_BUTTON(mb));
            return pop;
        };
    return mb;
}

} // namespace

AdwNavigationPage *pagePlaylist(const NavArgs &args)
{
    auto *s = new Pp;
    s->oid = args.get("oid");
    s->p = makePage(args, "Playlist", {false, 0});
    Page &p = s->p;
    g_object_set_data_full(G_OBJECT(p.page), "pp-state", s, +[](gpointer d) { delete static_cast<Pp *>(d); });
    s->columns = loadColumns();

    s->table = tableNew("list:playlist", playlistColumns(s), [s](JsonObject *r, guint) {
        const std::string id = jstr(r, "key");
        if (s->sel.ctrlClick(id))
            return;
        if (s->sel.on()) {   // selecting: a click picks the row instead of playing from it
            s->sel.toggle(id);
            return;
        }
        S().call("playPlaylist", J{{"how", "now"}, {"from", id}, {"playlist", ""}});
    });
    tableSetContext(s->table, [](GtkWidget *a, JsonObject *r) {
        openItemMenu(a, "track", jstr(r, "oid"),
                     J{{"context", "playlistItem"}, {"playlistItem", jstr(r, "key")}, {"title", jstr(r, "title")}, {"subtitle", artistOf(r)},
                       {"image", jstr(r, "image")}, {"albumKey", jstr(r, "albumKey")}});
    });
    GtkWidget *empty = statusPage("loom-playlist-symbolic", "This playlist is empty.");
    s->stack = stateStack(s->table.scroller, empty);
    s->errorPage = statusPage("dialog-warning-symbolic", "");
    gtk_widget_set_name(s->errorPage, "playlist-status");
    gtk_stack_add_named(GTK_STACK(s->stack), s->errorPage, "error");

    GtkWidget *root = vbox(0);
    GtkWidget *clamp = adw_clamp_new();
    adw_clamp_set_maximum_size(ADW_CLAMP(clamp), 1200);
    adw_clamp_set_tightening_threshold(ADW_CLAMP(clamp), 1200);
    s->hero = vbox(sp::m);
    gutterMargins(s->hero, sp::xl, sp::m);
    adw_clamp_set_child(ADW_CLAMP(clamp), s->hero);
    gtk_box_append(GTK_BOX(root), clamp);
    // Filter tracks: every word must be in the title, artist or album (the Core has no filter here, the rows are all loaded)
    GtkWidget *fentry = delayedEntry("Filter tracks", 250, [s](const std::string &text) {
        std::vector<std::string> words;
        for (const std::string &w : splitWords(lower(text)))
            words.push_back(w);
        s->filtering = !words.empty();
        if (words.empty()) {
            s->shown = -1;
        } else {
            gint64 n = 0;
            JsonArray *all = S().propArr("playlistRows");
            for (guint i = 0; i < jlen(all); ++i) {
                const std::string hay = lower(jstr(jat(all, i), "title") + " " + artistOf(jat(all, i)) + " " + albumOf(jat(all, i)));
                bool hit = true;
                for (const std::string &w : words)
                    hit = hit && hay.find(w) != std::string::npos;
                n += hit ? 1 : 0;
            }
            s->shown = n;
        }
        renderHero(s);
        tableSetFilter(s->table, words.empty() ? std::function<bool(JsonObject *)>() : [words](JsonObject *r) {
            const std::string hay = lower(jstr(r, "title") + " " + artistOf(r) + " " + albumOf(r));
            for (const std::string &w : words)
                if (hay.find(w) == std::string::npos)
                    return false;
            return true;
        });
        applyColumns(s);
    });
    gtk_widget_set_name(fentry, "playlist-filter");
    GtkWidget *fclamp = adw_clamp_new();
    adw_clamp_set_maximum_size(ADW_CLAMP(fclamp), 1200);
    adw_clamp_set_tightening_threshold(ADW_CLAMP(fclamp), 1200);
    setMargins(fentry, 0, sp::xl, sp::s, sp::xl);
    adw_clamp_set_child(ADW_CLAMP(fclamp), fentry);
    gtk_box_append(GTK_BOX(root), fclamp);
    gtk_box_append(GTK_BOX(root), s->stack);
    p.setContent(root, GTK_SCROLLED_WINDOW(s->table.scroller));
    adw_header_bar_pack_end(ADW_HEADER_BAR(p.header), columnChooser(s));
    {
        Selection &sel = s->sel;
        sel.surface = "playlist";
        sel.kind = "playlistItem";
        sel.itemKind = "track";
        sel.context = "playlistItem";
        auto rowFor = [](const std::string &item) -> JsonObject * {
            Model *m = S().model("list:playlist");
            for (int i = 0; i < m->count(); ++i)
                if (JsonObject *r = m->row(i); r && jstr(r, "key") == item)
                    return r;
            return nullptr;
        };
        sel.allIds = [] {
            std::vector<std::string> v;
            Model *m = S().model("list:playlist");
            for (int i = 0; i < m->count(); ++i)
                if (JsonObject *r = m->row(i))
                    v.push_back(jstr(r, "key"));
            return v;
        };
        sel.itemOid = [rowFor](const std::string &item) {
            JsonObject *r = rowFor(item);
            return r ? jstr(r, "oid") : std::string();
        };
        sel.singleHint = [rowFor](const std::string &item) {
            J hint{{"context", "playlistItem"}, {"playlistItem", item}};
            if (JsonObject *r = rowFor(item))
                hint.set("title", jstr(r, "title")).set("subtitle", artistOf(r)).set("image", jstr(r, "image")).set("albumKey", jstr(r, "albumKey"));
            return hint;
        };
        sel.modeChanged = [s](bool on) { tableSetWidth(s->table, "play", on ? 90 : 56); };
        attachSelection(p, sel, "Select tracks");
    }

    p.onShowing([oid = s->oid] {
        S().call("openPlaylist", J{{"oid", oid}});
        S().ensureAll("list:playlist");
    });
    S().watchMany(p.page, {"playlistInfo", "playlistRows", "playlistImprover"}, [s] {
        JsonObject *info = S().propObj("playlistInfo");
        const bool reord = info && jbool(info, "editable") && !jbool(info, "smart");
        if (s->reorderable != reord) {
            s->reorderable = reord;
            applyColumns(s);
        }
        renderHero(s);
        updateState(s);
    });
    S().watchModel(p.page, "list:playlist", [s](const ModelChange &c) {
        if (c.reset)
            S().ensureAll("list:playlist");
        updateState(s);
    });
    S().onEvent(p.page, "playlistDeleted", [oid = s->oid](JsonObject *m) {
        if (jstr(m, "oid") == oid)
            app().back();
    });
    p.onLayout(p.page, [s](bool narrow) {
        *s->narrow = narrow;
        tableShowHeader(s->table, !narrow);
        applyColumns(s);
        tableRefresh(s->table);
        renderHero(s);
    });
    if (!app().shot.out.empty()) {
        pageShotHooks()["improve"] = [s] {
            improveDialog(s->oid);
            return static_cast<GtkWidget *>(nullptr);
        };
        pageShotHooks()["menu"] = [s] {
            if (s->moreBtn)
                gtk_widget_activate(s->moreBtn);
            return lastItemMenu();
        };
        pageShotHooks()["row-menu"] = [s] {
            Model *m = S().model("list:playlist");
            if (JsonObject *r = m->row(1))
                openItemMenu(s->table.view, "track", jstr(r, "oid"),
                             J{{"context", "playlistItem"}, {"playlistItem", jstr(r, "key")}, {"title", jstr(r, "title")}, {"subtitle", artistOf(r)},
                               {"image", jstr(r, "image")}, {"albumKey", jstr(r, "albumKey")}});
            return lastItemMenu();
        };
    }
    return p.page;
}

} // namespace loom::gtk
