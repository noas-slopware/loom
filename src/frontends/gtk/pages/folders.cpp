// My Library > Folders as Roon lays it out: FAVORITES (folders hearted on their page), then FOLDERS,
// the storage roots with where each one lives. A folder's page has breadcrumbs, Play now + heart,
// Filter, and Roon's folder table: the Core sorts it (header clicks go to the folderView setting),
// the gear picks columns, subfolders open and tracks play. Narrow windows get two-line rows.
#include "pages.h"
#include "../spacing.h"

#include "../menus.h"
#include "../selection.h"
#include "table.h"
#include "../nowplaying.h"

#include <algorithm>
#include <memory>
#include <set>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

// --- Folders ---------------------------------------------------------------------------------
void fillFolderList(GtkWidget *list, const std::string &modelId)
{
    Model *m = S().model(modelId);
    clearChildren(list);
    const bool art = S().pref("folderArt", false);
    for (int i = 0; i < m->count(); ++i) {
        JsonObject *r = m->row(i);
        if (!r)
            continue;
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(r, "title").c_str());
        adw_action_row_set_subtitle(ADW_ACTION_ROW(row), jstr(r, "subtitle").c_str());
        GtkWidget *c = cover(art ? jstr(r, "image") : "", 44, CoverShape::Square, "folder-symbolic");
        gtk_widget_set_valign(c, GTK_ALIGN_CENTER);
        adw_action_row_add_prefix(ADW_ACTION_ROW(row), c);
        if (!jstr(r, "trailing").empty()) {
            GtkWidget *t = label(jstr(r, "trailing"), {"dim-label", "numeric"});
            gtk_widget_set_valign(t, GTK_ALIGN_CENTER);
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), t);
        }
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("go-next-symbolic"));
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
        const std::string location = jstr(r, "location"), path = jstr(r, "path");
        setRowActivate(row, [location, path] { app().openFolder(location, path); });
        gtk_list_box_append(GTK_LIST_BOX(list), row);
    }
    gtk_widget_set_visible(list, m->count() > 0);
}

// --- a folder's table ------------------------------------------------------------------------
struct FolderCol {
    const char *id;
    int ord;
    const char *title, *menu, *role;
    int width;          // 0 = shares the rest
    bool right;
};
const FolderCol kFolderCols[] = {
    {"TrackNumber", 0, "#", "Track number", "number", 48, true},
    {"Name", 1, "Name", "Name", "name", 0, false},
    {"TrackLength", 2, "Length", "Length", "length", 76, true},
    {"AlbumPerformedBy", 3, "Album Artist", "Album artist", "albumArtist", 150, false},
    {"TrackMainPerformer", 4, "Artist", "Artist", "artist", 160, false},
    {"TrackComposer", 5, "Composer", "Composer", "composer", 160, false},
    {"AlbumTitle", 6, "Album", "Album", "album", 150, false},
    {"Format", 7, "Format", "Format", "format", 170, false},
    {"Date", 8, "Release Date", "Release date", "date", 110, false},
    {"DateAdded", 9, "Date Added", "Date added", "added", 100, false},
    {"DateModified", 10, "Date Modified", "Date modified", "modified", 110, false},
    {"Size", 11, "Size", "Size", "size", 88, true},
    {"PlayCount", 12, "Plays", "Plays", "plays", 64, true},
    {"LastPlayed", 13, "Last Played", "Last played", "lastPlayed", 104, false},
};

bool ascendingNow(JsonObject *view)
{
    const int sort = int(jint(view, "sort", 1)), dir = int(jint(view, "direction", 0));
    // With no direction set, dates and plays run newest / most first, the rest A-Z.
    return dir == 1 || (dir == 0 && sort != 9 && sort != 10 && sort != 12 && sort != 13);
}

const char *leadIcon(const std::string &kind)
{
    return kind == "folder" ? "folder-symbolic" : kind == "track" ? "audio-x-generic-symbolic" : kind == "skipped" ? "action-unavailable-symbolic" : "text-x-generic-symbolic";
}

// The Name cell's lead: the folder's cover (when Roon shows folder art), a file icon, or bars on the playing track.
struct Lead {
    GtkWidget *stack, *art;
    void set(JsonObject *r)
    {
        const std::string kind = jstr(r, "kind");
        const bool np = kind == "track" && isNowPlaying(jstr(r, "trackKey"));
        gtk_stack_set_visible_child_name(GTK_STACK(stack), np ? "playing" : "art");
        coverSetKey(art, kind == "folder" && S().pref("folderArt", false) ? jstr(r, "image") : "");
        if (GtkWidget *ph = gtk_widget_get_first_child(art))
            if (GTK_IS_IMAGE(ph))
                gtk_image_set_from_icon_name(GTK_IMAGE(ph), leadIcon(kind));
    }
};

Lead makeLead(int size)
{
    Lead l;
    l.stack = gtk_stack_new();
    gtk_widget_set_valign(l.stack, GTK_ALIGN_CENTER);
    l.art = cover("", size, CoverShape::Square, "folder-symbolic");
    gtk_stack_add_named(GTK_STACK(l.stack), l.art, "art");
    GtkWidget *bars = nowPlayingBars();
    gtk_widget_set_size_request(bars, size, size);
    gtk_widget_set_halign(bars, GTK_ALIGN_CENTER);
    gtk_stack_add_named(GTK_STACK(l.stack), bars, "playing");
    return l;
}

GtkWidget *clipped(GtkWidget *l)
{
    gtk_label_set_wrap(GTK_LABEL(l), FALSE);
    gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(l), 1);
    gtk_widget_set_hexpand(l, TRUE);
    return l;
}

// LB-117: a track row's artist, composer and album as links (artist and composer keys, `albumKey`).
// The markup of one cell by its role; empty when the row has no link for it (the plain text shows then).
std::string linkCellMarkup(JsonObject *r, const std::string &role)
{
    if (jstr(r, "kind") != "track")
        return {};
    if (role == "artist")
        return peopleMarkup(jarr(r, "artists"));
    if (role == "composer")
        return peopleMarkup(jarr(r, "composers"));
    if (role == "album" && !jstr(r, "albumKey").empty() && !jstr(r, "album").empty())
        return "<a href=\"" + esc(href("album", jstr(r, "albumKey"))) + "\">" + esc(jstr(r, "album")) + "</a>";
    return {};
}

// The narrow row's second line: the artists, then the album, as links.
std::string trackLineMarkup(JsonObject *r)
{
    std::string out = peopleMarkup(jarr(r, "artists"));
    if (out.empty())
        out = esc(jstr(r, "artist").empty() ? jstr(r, "albumArtist") : jstr(r, "artist"));
    const std::string album = linkCellMarkup(r, "album");
    const std::string plain = album.empty() ? esc(jstr(r, "album")) : album;
    return out.empty() ? plain : plain.empty() ? out : out + " · " + plain;
}

bool playable(JsonObject *r) { return jstr(r, "kind") == "folder" || jstr(r, "kind") == "track"; }

// Roon's dialog_image_viewer: the image fitted to the window over a dark backdrop, a close button, previous and next.
void openImageViewer(const std::vector<std::string> &urls, size_t start)
{
    if (urls.empty())
        return;
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "Image");
    adw_dialog_set_content_width(d, 900);
    adw_dialog_set_content_height(d, 700);
    GtkWidget *tv = adw_toolbar_view_new();
    gtk_widget_add_css_class(tv, "image-viewer");
    GtkWidget *hb = adw_header_bar_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hb);
    adw_toolbar_view_set_extend_content_to_top_edge(ADW_TOOLBAR_VIEW(tv), TRUE);
    GtkWidget *ov = gtk_overlay_new();
    GtkWidget *pic = gtk_picture_new();
    gtk_picture_set_content_fit(GTK_PICTURE(pic), GTK_CONTENT_FIT_CONTAIN);
    gtk_widget_set_vexpand(pic, TRUE);
    gtk_widget_set_hexpand(pic, TRUE);
    gtk_overlay_set_child(GTK_OVERLAY(ov), pic);
    GtkWidget *prev = iconButton("go-previous-symbolic", "Previous", {"osd", "circular"});
    GtkWidget *next = iconButton("go-next-symbolic", "Next", {"osd", "circular"});
    gtk_widget_set_name(prev, "image-viewer-prev");
    gtk_widget_set_name(next, "image-viewer-next");
    for (GtkWidget *b : {prev, next}) {
        gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
        setMargins(b, sp::l);
        gtk_overlay_add_overlay(GTK_OVERLAY(ov), b);
    }
    gtk_widget_set_halign(prev, GTK_ALIGN_START);
    gtk_widget_set_halign(next, GTK_ALIGN_END);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), ov);
    adw_dialog_set_child(d, tv);
    auto at = std::make_shared<size_t>(start);
    auto show = [urls, at, pic, prev, next] {
        app().art.loadInto(GTK_PICTURE(pic), urls[*at], 1200, "1by1");
        gtk_widget_set_visible(prev, *at > 0);
        gtk_widget_set_visible(next, *at + 1 < urls.size());
    };
    onClick(prev, [at, show] {
        if (*at > 0) {
            --*at;
            show();
        }
    });
    onClick(next, [at, show, n = urls.size()] {
        if (*at + 1 < n) {
            ++*at;
            show();
        }
    });
    show();
    app().present(d);
}

// An auxiliary file of the folder: an image opens Roon's image viewer (the folder's images, previous / next), a document
// opens with the desktop's viewer (<artBase>/auxfile/<id>, Roon's "Open file").
void openAuxFile(JsonObject *r)
{
    const std::string base = S().propStr("artBase");
    if (base.empty() || jstr(r, "auxFileId").empty())
        return;
    if (jstr(r, "auxType") != "image") {
        openDocument(base + "/auxfile/" + jstr(r, "auxFileId"), jstr(r, "oid"));
        return;
    }
    std::vector<std::string> urls;
    size_t at = 0;
    Model *m = S().model("library:folderItems");
    for (int i = 0; i < m->count(); ++i)
        if (JsonObject *x = m->row(i); x && jstr(x, "auxType") == "image" && !jstr(x, "auxFileId").empty()) {
            if (jstr(x, "auxFileId") == jstr(r, "auxFileId"))
                at = urls.size();
            urls.push_back(base + "/auxfile/" + jstr(x, "auxFileId"));
        }
    openImageViewer(urls, at);
}

void openRow(JsonObject *r)
{
    if (jstr(r, "kind") == "file" && !jstr(r, "auxFileId").empty() && jstr(r, "auxFileId") != "0") {
        openAuxFile(r);
        return;
    }
    if (jstr(r, "kind") == "folder")
        app().openFolder(jstr(r, "location"), jstr(r, "path"));
    else if (jstr(r, "kind") == "track" && !jstr(r, "oid").empty())
        S().call("trackAction", J{{"oid", jstr(r, "oid")}, {"action", "now"}});
}

std::vector<TableColumn> folderColumns(Selection *sel = nullptr)
{
    std::vector<TableColumn> cols;
    for (const FolderCol &d : kFolderCols) {
        TableColumn c;
        c.id = d.id;
        c.title = d.title;
        c.width = d.width;
        c.expand = d.width == 0;
        c.sortable = true;
        const std::string role = d.role;
        const bool right = d.right;
        if (role == "name") {
            c.make = [sel] {
                auto *tc = new TableCell;
                GtkWidget *row = hbox(sp::m);
                setMargins(row, sp::s, sp::s, sp::s, sp::s);
                GtkWidget *check = sel ? folderRowCheck(*sel, tc) : nullptr;   // selection mode
                if (check)
                    gtk_box_append(GTK_BOX(row), check);
                auto *lead = new Lead(makeLead(44));
                g_object_set_data_full(G_OBJECT(row), "lead", lead, +[](gpointer p) { delete static_cast<Lead *>(p); });
                gtk_box_append(GTK_BOX(row), lead->stack);
                GtkWidget *texts = vbox(0);
                gtk_widget_set_valign(texts, GTK_ALIGN_CENTER);
                gtk_widget_set_hexpand(texts, TRUE);
                gtk_widget_set_size_request(texts, 160, -1);
                GtkWidget *name = clipped(label(""));
                GtkWidget *sub = clipped(label("", {"dim-label", "caption"}));
                gtk_box_append(GTK_BOX(texts), name);
                gtk_box_append(GTK_BOX(texts), sub);
                gtk_box_append(GTK_BOX(row), texts);
                GtkWidget *openBtn = gtk_button_new_with_label("Open file");
                addClasses(openBtn, {"flat"});
                gtk_widget_set_valign(openBtn, GTK_ALIGN_CENTER);
                gtk_widget_set_visible(openBtn, FALSE);
                gtk_box_append(GTK_BOX(row), openBtn);
                onClick(openBtn, [tc] {
                    if (tc->row)
                        openAuxFile(tc->row);
                });
                tc->root = row;
                auto update = [tc, lead, name, sub, openBtn, check] {
                    JsonObject *r = tc->row;
                    if (!r)
                        return;
                    if (check)
                        folderRowCheckSync(check, r);
                    lead->set(r);
                    std::string marks;
                    if (jstr(r, "kind") == "track") {
                        auto tag = [&marks](const char *t) { marks += std::string("  <span foreground=\"#e01b24\" size=\"small\" weight=\"bold\">") + t + "</span>"; };
                        if (jhas(r, "available") && !jbool(r, "available"))
                            tag("Unavailable");
                        if (jbool(r, "corrupt"))
                            tag("Corrupt");
                        if (jbool(r, "isLive"))
                            tag("Live");
                    }
                    gtk_label_set_markup(GTK_LABEL(name), (esc(jstr(r, "name")) + marks).c_str());
                    const bool aux = jstr(r, "kind") == "file" && !jstr(r, "auxFileId").empty() && jstr(r, "auxFileId") != "0";
                    gtk_widget_set_visible(openBtn, aux && jstr(r, "auxType") != "image");
                    if (jstr(r, "kind") == "skipped") {
                        gtk_label_set_text(GTK_LABEL(sub), (jstr(r, "reasonText").empty() ? jstr(r, "subtitle") : jstr(r, "reasonText")).c_str());
                        gtk_widget_add_css_class(sub, "error");
                        gtk_widget_remove_css_class(sub, "dim-label");
                        gtk_widget_set_visible(sub, TRUE);
                        return;
                    }
                    gtk_widget_remove_css_class(sub, "error");
                    gtk_widget_add_css_class(sub, "dim-label");
                    if (playable(r))
                        gtk_widget_remove_css_class(name, "dim-label");
                    else
                        gtk_widget_add_css_class(name, "dim-label");
                    const std::string s = jstr(r, "kind") == "track" ? std::string() : jstr(r, "subtitle");
                    gtk_label_set_text(GTK_LABEL(sub), s.c_str());
                    gtk_widget_set_visible(sub, !s.empty());
                };
                tc->bind = [update](JsonObject *, guint) { update(); };
                tc->refresh = update;
                return tc;
            };
        } else {
            c.make = [role, right] {
                auto *tc = new TableCell;
                GtkWidget *l = clipped(linkLabel("", {"dim-label", "numeric"}, right ? 1.0f : 0.0f));
                gtk_widget_set_margin_end(l, sp::m);
                tc->root = l;
                tc->bind = [l, role](JsonObject *r, guint) {
                    const std::string links = linkCellMarkup(r, role);
                    linkLabelSet(l, links.empty() ? esc(jstr(r, role.c_str())) : links);
                };
                return tc;
            };
        }
        cols.push_back(std::move(c));
    }
    TableColumn more;
    more.id = "more";
    more.width = 56;
    more.make = [] {
        auto *tc = new TableCell;
        GtkWidget *b = iconButton("view-more-horizontal-symbolic", "More", {"flat", "circular"});
        tc->root = b;
        onClick(b, [tc, b] {
            if (tc->row)
                trackMenuFor(b, tc->row, "folder");
        });
        tc->bind = [b](JsonObject *r, guint) { gtk_widget_set_visible(b, jstr(r, "kind") == "track"); };
        return tc;
    };
    cols.push_back(std::move(more));
    return cols;
}

// The two-line rows for narrow windows.
GtkWidget *folderListView(const std::string &modelId)
{
    GtkListItemFactory *f = gtk_signal_list_item_factory_new();
    struct RowW {
        Lead lead;
        GtkWidget *name, *sub, *trail, *more;
        LoomRow *item = nullptr;
    };
    g_signal_connect(f, "setup", cb(+[](GtkSignalListItemFactory *, GObject *obj, gpointer) {
        auto *w = new RowW{makeLead(44), nullptr, nullptr, nullptr, nullptr};
        GtkWidget *row = hbox(sp::m);
        setMargins(row, sp::s, sp::s, sp::s, sp::s);
        gtk_box_append(GTK_BOX(row), w->lead.stack);
        GtkWidget *texts = vbox(0);
        gtk_widget_set_valign(texts, GTK_ALIGN_CENTER);
        gtk_widget_set_hexpand(texts, TRUE);
        w->name = clipped(label(""));
        w->sub = clipped(linkLabel("", {"dim-label", "caption"}));
        gtk_box_append(GTK_BOX(texts), w->name);
        gtk_box_append(GTK_BOX(texts), w->sub);
        gtk_box_append(GTK_BOX(row), texts);
        w->trail = label("", {"dim-label", "numeric", "caption"}, 1.0f);
        gtk_box_append(GTK_BOX(row), w->trail);
        w->more = iconButton("view-more-horizontal-symbolic", "More", {"flat", "circular"});
        gtk_box_append(GTK_BOX(row), w->more);
        onClick(w->more, [w] {
            if (JsonObject *r = loom_row_get(w->item))
                trackMenuFor(w->more, r, "folder");
        });
        onContextMenu(row, [row, w](double x, double y) {
            JsonObject *r = loom_row_get(w->item);
            if (r && jstr(r, "kind") == "track" && !jstr(r, "oid").empty())
                atPointer(row, x, y, [&] { trackMenuFor(row, r, "folder"); });
        });
        g_object_set_data_full(G_OBJECT(row), "roww", w, +[](gpointer p) { delete static_cast<RowW *>(p); });
        gtk_list_item_set_child(GTK_LIST_ITEM(obj), row);
    }), nullptr);
    g_signal_connect(f, "bind", cb(+[](GtkSignalListItemFactory *, GObject *obj, gpointer) {
        auto *item = GTK_LIST_ITEM(obj);
        auto *w = static_cast<RowW *>(g_object_get_data(G_OBJECT(gtk_list_item_get_child(item)), "roww"));
        w->item = LOOM_ROW(gtk_list_item_get_item(item));
        JsonObject *r = loom_row_get(w->item);
        const std::string kind = jstr(r, "kind");
        w->lead.set(r);
        std::string marks;
        if (kind == "track") {
            auto tag = [&marks](const char *t) { marks += std::string("  <span foreground=\"#e01b24\" size=\"small\" weight=\"bold\">") + t + "</span>"; };
            if (jhas(r, "available") && !jbool(r, "available"))
                tag("Unavailable");
            if (jbool(r, "corrupt"))
                tag("Corrupt");
            if (jbool(r, "isLive"))
                tag("Live");
        }
        gtk_label_set_markup(GTK_LABEL(w->name), (esc(jstr(r, "name")) + marks).c_str());
        if (playable(r))
            gtk_widget_remove_css_class(w->name, "dim-label");
        else
            gtk_widget_add_css_class(w->name, "dim-label");
        std::string sub = esc(jstr(r, "subtitle"));
        if (kind == "track")
            sub = trackLineMarkup(r);
        if (kind == "skipped" && !jstr(r, "reasonText").empty())
            sub = esc(jstr(r, "reasonText"));
        if (kind == "skipped") {
            gtk_widget_add_css_class(w->sub, "error");
            gtk_widget_remove_css_class(w->sub, "dim-label");
        } else {
            gtk_widget_remove_css_class(w->sub, "error");
            gtk_widget_add_css_class(w->sub, "dim-label");
        }
        if (kind == "file" && !jstr(r, "auxFileId").empty() && jstr(r, "auxFileId") != "0")
            sub = jstr(r, "auxType") == "image" ? "Image" : "Open file";   // a tap opens it (the viewer or the document)
        linkLabelSet(w->sub, sub);
        gtk_widget_set_visible(w->sub, !sub.empty());
        gtk_label_set_text(GTK_LABEL(w->trail), jstr(r, kind == "track" ? "length" : "size").c_str());
        gtk_widget_set_visible(w->more, kind == "track");
    }), nullptr);
    GtkSelectionModel *sel = GTK_SELECTION_MODEL(gtk_no_selection_new(G_LIST_MODEL(g_object_ref(S().list(modelId)))));
    GtkWidget *lv = gtk_list_view_new(sel, f);
    gtk_widget_add_css_class(lv, "navigation-sidebar");
    gtk_list_view_set_single_click_activate(GTK_LIST_VIEW(lv), TRUE);
    g_signal_connect(lv, "activate", cb(+[](GtkListView *, guint pos, gpointer ud) {
        JsonObject *r = S().model(*static_cast<std::string *>(ud))->row(int(pos));
        if (r)
            openRow(r);
    }), new std::string(modelId));
    return lv;
}

struct Fp {
    Page p;
    std::string location, path, filter;
    Table table;
    Selection sel;
    GtkWidget *crumbs = nullptr, *hero = nullptr, *count = nullptr, *stack = nullptr, *views = nullptr, *filterToggle = nullptr, *filterEntry = nullptr;
    GtkWidget *filterRev = nullptr, *gear = nullptr, *heart = nullptr, *heroBox = nullptr;
    guint timer = 0;
    bool narrow = false;
    ~Fp()
    {
        if (timer)
            g_source_remove(timer);
    }
};

JsonObject *mineInfo(Fp *s)
{
    JsonObject *fi = S().propObj("folderInfo");
    return fi && jstr(fi, "location") == s->location && jstr(fi, "path") == s->path ? fi : nullptr;
}

void applyView(Fp *s)
{
    JsonObject *view = S().propObj("folderView");
    std::set<std::string> on;
    JsonArray *cols = jarr(view, "columns");
    for (guint i = 0; i < jlen(cols); ++i)
        on.insert(jstrAt(cols, i));
    for (const FolderCol &d : kFolderCols)
        tableSetVisible(s->table, d.id, on.count(d.id) > 0);
    const int sort = int(jint(view, "sort", 1));
    for (const FolderCol &d : kFolderCols)
        if (d.ord == sort) {
            tableSetSort(s->table, d.id, ascendingNow(view) ? GTK_SORT_ASCENDING : GTK_SORT_DESCENDING);
            break;
        }
}

void renderHeader(Fp *s)
{
    JsonObject *fi = mineInfo(s);
    // Breadcrumbs: All folders > <storage> > ... > <this folder>.
    clearChildren(s->crumbs);
    GtkWidget *all = gtk_button_new_with_label("All folders");
    gtk_widget_add_css_class(all, "flat");
    onClick(all, [] { app().go("folders"); });
    adw_wrap_box_append(ADW_WRAP_BOX(s->crumbs), all);
    JsonArray *crumbs = jarr(fi, "crumbs");
    for (guint i = 0; i < jlen(crumbs); ++i) {
        JsonObject *c = jat(crumbs, i);
        adw_wrap_box_append(ADW_WRAP_BOX(s->crumbs), gtk_image_new_from_icon_name("go-next-symbolic"));
        if (i + 1 == jlen(crumbs)) {
            adw_wrap_box_append(ADW_WRAP_BOX(s->crumbs), label(jstr(c, "name"), {"heading"}));
        } else {
            GtkWidget *b = gtk_button_new_with_label(jstr(c, "name").c_str());
            gtk_widget_add_css_class(b, "flat");
            const std::string loc = s->location, path = jstr(c, "path");
            onClick(b, [loc, path] { app().openFolder(loc, path); });
            adw_wrap_box_append(ADW_WRAP_BOX(s->crumbs), b);
        }
    }

    clearChildren(s->hero);
    if (!fi)
        return;
    const std::string err = jstr(fi, "error");
    const std::string title = jstr(fi, "title");
    s->p.setTitle(title, err.empty() ? jstr(fi, "subtitle") : "");
    GtkWidget *row = hbox(s->narrow ? sp::m : sp::xl);
    gtk_box_append(GTK_BOX(row), cover(S().pref("folderArt", false) ? jstr(fi, "image") : "", s->narrow ? 96 : 128, CoverShape::Square, "folder-symbolic",
                                       s->narrow ? "small" : "large"));
    GtkWidget *info = vbox(sp::s);
    gtk_widget_set_valign(info, GTK_ALIGN_END);
    gtk_widget_set_hexpand(info, TRUE);
    GtkWidget *t = label(title, {s->narrow ? "title-2" : "hero-title"});
    gtk_label_set_wrap(GTK_LABEL(t), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(t), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_lines(GTK_LABEL(t), 2);
    gtk_label_set_ellipsize(GTK_LABEL(t), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(t), 1);
    gtk_box_append(GTK_BOX(info), t);
    const std::string sub = !err.empty() ? err : jbool(fi, "loading") ? "Loading…" : !jstr(fi, "countText").empty() ? jstr(fi, "countText") : jstr(fi, "subtitle");
    gtk_box_append(GTK_BOX(info), label(sub, {"dim-label"}));
    if (err.empty() && !jbool(fi, "loading")) {
        GtkWidget *btns = hbox(sp::s);
        gtk_widget_set_margin_top(btns, sp::s);
        gtk_box_append(GTK_BOX(btns), playSplit("folder", [](const std::string &how) { S().call("playFolder", J{{"how", how}}); }));
        // The heart is the folder's IsFavorite as the Core reports it, never a local toggle.
        const bool fav = jbool(fi, "favorite");
        s->heart = heartButton(fav, [](bool on) { S().call("favoriteFolder", J{{"on", on}}); });
        gtk_widget_remove_css_class(s->heart, "flat");
        gtk_widget_set_tooltip_text(s->heart, fav ? "Remove from favorite folders" : "Add to favorite folders");
        gtk_box_append(GTK_BOX(btns), s->heart);
        gtk_box_append(GTK_BOX(info), btns);
    }
    gtk_box_append(GTK_BOX(row), info);
    gtk_box_append(GTK_BOX(s->hero), row);
}

void renderState(Fp *s)
{
    JsonObject *fi = mineInfo(s);
    Model *m = S().model("library:folderItems");
    const bool loadingInfo = !fi || jbool(fi, "loading");
    const char *st = fi && !jstr(fi, "error").empty() ? "error" : loadingInfo ? "loading" : m->count() > 0 ? "content" : m->loading ? "loading" : "empty";
    stateSet(s->stack, st);
    if (fi && !jstr(fi, "error").empty()) {
        // The page for an error: Roon's sentence from the Core.
        GtkWidget *errPage = gtk_stack_get_child_by_name(GTK_STACK(s->stack), "error");
        adw_status_page_set_title(ADW_STATUS_PAGE(errPage), jstr(fi, "error").c_str());
    }
    const std::string text = m->loading && m->count() == 0 ? "Loading…" : m->count() == 1 ? "1 item" : std::to_string(m->count()) + " items";
    gtk_label_set_text(GTK_LABEL(s->count), fi && jstr(fi, "error").empty() ? text.c_str() : "");
}

void sendFilter(Fp *s)
{
    S().call("openFolder", J{{"location", s->location}, {"path", s->path}, {"filter", s->filter}});
}

GtkWidget *columnsMenu(Fp *s)
{
    GtkWidget *mb = gtk_menu_button_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(mb), "emblem-system-symbolic");
    gtk_widget_set_tooltip_text(mb, "Columns");
    gtk_widget_set_valign(mb, GTK_ALIGN_CENTER);
    GtkWidget *pop = gtk_popover_new();
    GtkWidget *box = vbox(sp::xs);
    setMargins(box, sp::s);
    GtkWidget *head = label("Columns", {"heading"});
    setMargins(head, sp::xs, sp::s, sp::s, sp::s);
    gtk_box_append(GTK_BOX(box), head);
    auto *checks = new std::vector<std::pair<std::string, GtkWidget *>>;
    g_object_set_data_full(G_OBJECT(box), "checks", checks, +[](gpointer p) { delete static_cast<std::vector<std::pair<std::string, GtkWidget *>> *>(p); });
    auto *syncing = new bool(false);
    g_object_set_data_full(G_OBJECT(box), "syncing", syncing, +[](gpointer p) { delete static_cast<bool *>(p); });
    for (const FolderCol &d : kFolderCols) {
        GtkWidget *cbtn = gtk_check_button_new_with_label(d.menu);
        const std::string id = d.id;
        on(cbtn, "toggled", [cbtn, id, syncing] {
            if (*syncing)
                return;
            JsonObject *view = S().propObj("folderView");
            std::vector<std::string> cols;
            JsonArray *cur = jarr(view, "columns");
            for (guint i = 0; i < jlen(cur); ++i)
                cols.push_back(jstrAt(cur, i));
            const bool want = gtk_check_button_get_active(GTK_CHECK_BUTTON(cbtn));
            auto it = std::find(cols.begin(), cols.end(), id);
            if (want && it == cols.end())
                cols.push_back(id);
            else if (!want && it != cols.end() && cols.size() > 1)
                cols.erase(it);
            S().setSetting("folderView", J{{"columns", Jv::strings(cols)}});
        });
        checks->emplace_back(id, cbtn);
        gtk_box_append(GTK_BOX(box), cbtn);
    }
    GtkWidget *restore = gtk_button_new_with_label("Restore Defaults");
    gtk_widget_add_css_class(restore, "flat");
    gtk_widget_set_margin_top(restore, sp::s);
    onClick(restore, [] {
        JsonArray *def = jarr(S().propObj("folderView"), "defaultColumns");
        std::vector<std::string> cols;
        for (guint i = 0; i < jlen(def); ++i)
            cols.push_back(jstrAt(def, i));
        if (!cols.empty())
            S().setSetting("folderView", J{{"columns", Jv::strings(cols)}});
    });
    gtk_box_append(GTK_BOX(box), restore);
    gtk_popover_set_child(GTK_POPOVER(pop), box);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), pop);
    // The checks follow the Core's view.
    S().watch(box, "folderView", [box, checks, syncing] {
        JsonArray *cols = jarr(S().propObj("folderView"), "columns");
        std::set<std::string> on;
        for (guint i = 0; i < jlen(cols); ++i)
            on.insert(jstrAt(cols, i));
        *syncing = true;
        for (auto &[id, w] : *checks) {
            gtk_check_button_set_active(GTK_CHECK_BUTTON(w), on.count(id) > 0);
            gtk_widget_set_sensitive(w, !(on.size() == 1 && on.count(id)));
        }
        *syncing = false;
    });
    if (!app().shot.out.empty())
        pageShotHooks()["columns"] = [mb, pop] {
            gtk_menu_button_popup(GTK_MENU_BUTTON(mb));
            return pop;
        };
    (void)s;
    return mb;
}

} // namespace

AdwNavigationPage *pageFolders(const NavArgs &args)
{
    Page p = makePage(args, "Folders", {true, 1100});
    GtkWidget *favHead = label("Favorites", {"heading"});
    GtkWidget *hint = label("Click the favorite button on a folder to add it to your favorites.", {"dim-label"});
    gtk_label_set_wrap(GTK_LABEL(hint), TRUE);
    GtkWidget *favList = boxedList();
    GtkWidget *rootHead = label("Folders", {"heading"});
    GtkWidget *rootList = boxedList();
    GtkWidget *empty = statusPage("folder-symbolic", "");
    GtkWidget *loading = spinnerPage();
    for (GtkWidget *w : {favHead, hint, favList, rootHead, rootList, empty, loading})
        gtk_box_append(GTK_BOX(p.body), w);
    gtk_widget_set_vexpand(empty, FALSE);
    gtk_widget_add_css_class(empty, "compact");
    gtk_box_set_spacing(GTK_BOX(p.body), sp::m);   // a heading to its list
    gtk_widget_set_margin_top(rootHead, sp::section - sp::m);   // one section to the next: 24, as on every page

    auto update = [p, hint, favList, rootList, rootHead, empty, loading] {
        fillFolderList(favList, "list:folderFavorites");
        fillFolderList(rootList, "list:folderRoots");
        Model *roots = S().model("list:folderRoots"), *favs = S().model("list:folderFavorites");
        const std::string status = S().propStr("foldersStatus");
        const bool ready = status == "ready";
        const int n = roots->count();
        gtk_widget_set_visible(hint, favs->count() == 0 && n > 0);
        gtk_widget_set_visible(rootHead, n > 0);
        gtk_widget_set_visible(loading, n == 0 && !ready && (status == "loading" || status.empty()));
        gtk_widget_set_visible(empty, n == 0 && (ready || (status != "loading" && !status.empty())));
        adw_status_page_set_title(ADW_STATUS_PAGE(empty), ready ? "You don't have any watched folders in your library." : status.c_str());
        p.setTitle("Folders", n == 1 ? "1 storage location" : n > 1 ? std::to_string(n) + " storage locations" : "");
    };
    gtk_widget_set_visible(favHead, TRUE);
    S().watchModel(p.page, "list:folderRoots", [update](const ModelChange &) { update(); });
    S().watchModel(p.page, "list:folderFavorites", [update](const ModelChange &) { update(); });
    S().watchMany(p.page, {"foldersStatus", "prefs"}, update);
    auto load = [] {
        S().call("loadList", J{{"name", "folders"}});
        S().ensureAll("list:folderRoots");
        S().ensureAll("list:folderFavorites");
    };
    p.onShowing(load);
    // Opened before the Core's session was up (or it came back): ask again.
    S().watch(p.page, "internalLink", [load] {
        if (S().propStr("internalLink") == "connected")
            load();
    }, false);
    return p.page;
}

AdwNavigationPage *pageFolder(const NavArgs &args)
{
    auto *s = new Fp;
    s->location = args.get("location");
    s->path = args.get("path");
    s->p = makePage(args, "Folder", {false, 0});
    Page &p = s->p;
    g_object_set_data_full(G_OBJECT(p.page), "fp-state", s, +[](gpointer d) { delete static_cast<Fp *>(d); });

    s->crumbs = adw_wrap_box_new();
    adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(s->crumbs), sp::xs);
    adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(s->crumbs), sp::xs);
    s->hero = vbox(0);
    s->count = label("", {"dim-label"});
    gtk_widget_set_hexpand(s->count, TRUE);
    s->filterToggle = gtk_toggle_button_new();
    GtkWidget *fc = adw_button_content_new();
    adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(fc), "loom-filter-symbolic");
    adw_button_content_set_label(ADW_BUTTON_CONTENT(fc), "Filter");
    gtk_button_set_child(GTK_BUTTON(s->filterToggle), fc);
    gtk_widget_set_valign(s->filterToggle, GTK_ALIGN_CENTER);
    s->gear = columnsMenu(s);
    s->filterEntry = gtk_search_entry_new();
    gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(s->filterEntry), "Filter");
    s->filterRev = gtk_revealer_new();
    gtk_revealer_set_child(GTK_REVEALER(s->filterRev), s->filterEntry);
    GtkWidget *bar = hbox(sp::s);
    gtk_box_append(GTK_BOX(bar), s->count);
    gtk_box_append(GTK_BOX(bar), s->filterToggle);
    gtk_box_append(GTK_BOX(bar), s->gear);

    GtkWidget *head = vbox(sp::m);
    gutterMargins(head, sp::m, sp::s);
    gtk_box_append(GTK_BOX(head), s->crumbs);
    gtk_box_append(GTK_BOX(head), s->hero);
    gtk_box_append(GTK_BOX(head), bar);
    gtk_box_append(GTK_BOX(head), s->filterRev);
    GtkWidget *clamp = adw_clamp_new();
    adw_clamp_set_maximum_size(ADW_CLAMP(clamp), 1200);
    adw_clamp_set_tightening_threshold(ADW_CLAMP(clamp), 1200);
    adw_clamp_set_child(ADW_CLAMP(clamp), head);

    s->table = tableNew("library:folderItems", folderColumns(&s->sel), [](JsonObject *r, guint) { openRow(r); },
                        [s](const std::string &id, GtkSortType) {
                            int ord = -1;
                            for (const FolderCol &d : kFolderCols)
                                if (id == d.id)
                                    ord = d.ord;
                            JsonObject *view = S().propObj("folderView");
                            if (ord == int(jint(view, "sort", 1)))
                                S().setSetting("folderView", J{{"direction", ascendingNow(view) ? 2 : 1}});
                            else
                                S().setSetting("folderView", J{{"sort", ord}, {"direction", 0}});
                            applyView(s);
                        });
    tableSetContext(s->table, [](GtkWidget *a, JsonObject *r) {
        if (jstr(r, "kind") == "track")
            trackMenuFor(a, r, "folder");
    });
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(s->table.scroller), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    GtkWidget *listScroller = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(listScroller), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(listScroller, TRUE);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(listScroller), folderListView("library:folderItems"));
    s->views = gtk_stack_new();
    gtk_stack_add_named(GTK_STACK(s->views), s->table.scroller, "table");
    gtk_stack_add_named(GTK_STACK(s->views), listScroller, "list");

    s->stack = stateStack(s->views, statusPage("folder-symbolic", "This folder is empty."));
    gtk_stack_add_named(GTK_STACK(s->stack), statusPage("folder-symbolic", ""), "error");
    GtkWidget *root = vbox(0);
    gtk_box_append(GTK_BOX(root), clamp);
    gtk_box_append(GTK_BOX(root), s->stack);
    p.setContent(root, GTK_SCROLLED_WINDOW(s->table.scroller));
    setupFolderSelection(p, s->sel);   // "N tracks selected"

    on(s->filterToggle, "toggled", [s] {
        const bool on = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(s->filterToggle));
        gtk_revealer_set_reveal_child(GTK_REVEALER(s->filterRev), on);
        if (on) {
            gtk_widget_grab_focus(s->filterEntry);
        } else if (!s->filter.empty()) {
            gtk_editable_set_text(GTK_EDITABLE(s->filterEntry), "");
            s->filter.clear();
            sendFilter(s);
        }
    });
    on(s->filterEntry, "search-changed", [s] {
        if (s->timer)
            g_source_remove(s->timer);
        s->timer = g_timeout_add(300, +[](gpointer d) -> gboolean {
            auto *s = static_cast<Fp *>(d);
            s->timer = 0;
            s->filter = gtk_editable_get_text(GTK_EDITABLE(s->filterEntry));
            sendFilter(s);
            return G_SOURCE_REMOVE;
        }, s);
    });
    on(s->filterEntry, "stop-search", [s] { gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(s->filterToggle), FALSE); });

    auto load = [s] { S().call("openFolder", J{{"location", s->location}, {"path", s->path}, {"filter", ""}}); };
    p.onShowing(load);
    S().watch(p.page, "internalLink", [s, load] {
        if (S().propStr("internalLink") == "connected")
            load();
    }, false);
    S().watch(p.page, "folderInfo", [s] {
        renderHeader(s);
        renderState(s);
    });
    S().watchMany(p.page, {"folderView"}, [s] { applyView(s); });
    S().watch(p.page, "prefs", [s] {
        renderHeader(s);
        tableRefresh(s->table);
    }, false);
    S().watchModel(p.page, "library:folderItems", [s](const ModelChange &) { renderState(s); });
    p.onLayout(p.page, [s](bool narrow) {
        s->narrow = narrow;
        gtk_stack_set_visible_child_name(GTK_STACK(s->views), narrow ? "list" : "table");
        gtk_widget_set_visible(s->gear, !narrow);
        renderHeader(s);
    });
    applyView(s);
    if (!app().shot.out.empty())
        pageShotHooks()["filter"] = [s] {
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(s->filterToggle), TRUE);
            return static_cast<GtkWidget *>(nullptr);
        };
    return p.page;
}

} // namespace loom::gtk
